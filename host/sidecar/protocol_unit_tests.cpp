// SPDX-License-Identifier: GPL-3.0-only
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
// Compile the real helper with Qt's keyword macro in scope, before session.h includes it.
#include <nlohmann/json.hpp>
#define slots
#include "../document/telemetry_taps.h"
#undef slots
#include "../audio/asio_diagnose.h"
#include "../audio/callback_render.h"
#include "../audio/portaudio_service.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "d5_gap_deadline.h"
#include "devices.h"
#include "../osc/codec.h"
#include "midi_service.h"
#include "null_sink_wait.h"
#include "runtime_patch.h"
#include "session.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
using namespace wirescape::sidecar;
void check(bool ok) {
    if (!ok) throw std::runtime_error("sidecar unit assertion failed");
}
void midi_hotplug_observation() {
    using namespace wirescape::midi;
    ObservedMidi backend(true, false);
    const Endpoint m8{"Test MIDI 1", "Test:Test MIDI 1"}, pad{"Pad", "pad"};
    check(backend.set_fake_endpoints({m8, pad}));
    std::vector<ws2_event> events;
    events.reserve(16);
    Sink sink{&events, [](void* context, uint32_t, const ws2_event& event, uint64_t) noexcept -> int {
        static_cast<std::vector<ws2_event>*>(context)->push_back(event);
        return WS2_OK;
    }};
    Service service(backend, sink);
    check(service.enable({m8.name, m8.system_name}) && service.enable({pad.name, pad.system_name}));
    check(service.subscribe({1, {}, true}));
    const std::vector<Endpoint> remembered{m8, pad};
    auto listing = [&] { return midi_devices({backend.observed(), remembered}, true); };
    service.poll();
    backend.arm_learning(true);
    check(backend.learning() == Json({{"armed", true}}));
    uint8_t first_cc[]{0xB0, 21, 74};
    check(backend.inject(m8, first_cc, 3, app_engine_clock_ns()));
    check(backend.learning()["deviceId"] == "Test MIDI 1|Test:Test MIDI 1");
    auto initial = listing();
    check(initial.size() == 2 && initial[0]["enabled"] == true);
    const uint8_t a[]{0x90, 60, 100}, b[]{0x90, 62, 100};
    check(backend.inject(m8, a, 3, app_engine_clock_ns()));
    check(backend.inject(pad, b, 3, app_engine_clock_ns()));
    service.poll();
    check(backend.held() == Json::array({60, 62}));
    events.clear();
    check(backend.set_fake_endpoints({pad})); service.poll();
    check(listing() != initial && listing().size() == 1);
    check(backend.learning() == Json({{"armed", true}})); // removed slot cannot be remapped
    check(backend.held() == Json::array({62}));
    check(events.size() == 1 && events[0].type == WS2_NOTE_CHOKE && events[0].source_id == 1);
    check(service.endpoint_states()[0].saved.system_name == m8.system_name);
    check(!backend.inject(m8, a, 3, app_engine_clock_ns()));
    check(backend.set_fake_endpoints({m8, pad})); service.poll();
    check(listing() == initial); // Same IDs and enabled choices return without a new selection.
    check(backend.inject(m8, a, 3, app_engine_clock_ns())); service.poll();
    check(backend.learning() == Json({{"armed", true}}));
    check(backend.held() == Json::array({60, 62}) && events.back().source_id == 1);
    service.stop();
    check(backend.held().empty());
}
void midi_learn_observation() {
    using namespace wirescape::midi;
    ObservedMidi fake(true, false);
    auto endpoints = fake.endpoints();
    check(endpoints.size() == 1);
    check(fake.open(endpoints[0], {}));
    uint8_t cc[]{0xB3, 21, 64};
    check(fake.inject(endpoints[0], cc, 3, app_engine_clock_ns()));
    check(fake.learning().is_null()); // unarmed callbacks publish nothing
    fake.arm_learning(true);
    check(fake.learning() == Json({{"armed", true}}));
    check(fake.inject(endpoints[0], cc, 3, app_engine_clock_ns()));
    const auto first = fake.learning();
    check(first["armed"] == true && first["channel"] == 4 && first["controller"] == 21);
    check(first["value"] == 64 && first["deviceId"] == "Test MIDI 1|Test:Test MIDI 1");
    check(first["seq"].is_string());
    uint64_t allocations = 0;
    {
        allocation_watch::ThreadScope scope;
        for (int i = 0; i < 1000; ++i) {
            cc[1] = uint8_t(i % 128);
            cc[2] = uint8_t((i * 3) % 128);
            check(fake.inject(endpoints[0], cc, 3, app_engine_clock_ns()));
        }
        allocations = scope.allocations();
    }
    check(allocations == 0);
    const auto newest = fake.learning();
    check(newest["seq"] != first["seq"] && newest["controller"] == cc[1] && newest["value"] == cc[2]);
    check(newest.size() == 6); // one observation, not a queue/history
    fake.expire_learning(std::chrono::steady_clock::now() + std::chrono::seconds(31));
    check(fake.learning()["armed"] == true); // captured: no no-capture timeout
    fake.arm_learning(true);
    check(fake.learning() == Json({{"armed", true}})); // rearm resets the observation
    fake.expire_learning(std::chrono::steady_clock::now() + std::chrono::seconds(31));
    check(fake.learning().is_null());
    fake.arm_learning(true);
    uint32_t ump_cc[]{0x20BF7F01}; // MIDI 1 UMP: channel 16, controller 127, value 1
    check(fake.inject_ump(endpoints[0], ump_cc, 1, app_engine_clock_ns()));
    check(fake.learning()["channel"] == 16 && fake.learning()["controller"] == 127);
    fake.close(endpoints[0]);
    check(fake.learning() == Json({{"armed", true}}));
    fake.arm_learning(false);
    check(fake.learning().is_null());
}

// P1-e: deterministic MIDI callback witness with the control/writer held.
// Use the existing ObservedMidi injection seam, not a second parser or queue.
void controller_stream_midi_observation() {
    using namespace wirescape::midi;
    auto scripted = std::make_unique<ScriptedBackend>();
    auto *source = scripted.get();
    ObservedMidi fake(false, false, std::move(scripted));
    auto endpoints = fake.endpoints();
    check(endpoints.size() == 1 && fake.open(endpoints[0], {}));
    auto &capture = fake.controller_stream();
    const uint8_t initial[]{0xB0, 1, 7};
    check(source->inject(initial, 3, app_engine_clock_ns()));
    check(capture.drain().empty() && capture.status().is_null());
    capture.configure({"cc", "pc", "note"}, false);
    uint64_t allocations;
    {
        allocation_watch::ThreadScope scope;
        const uint8_t cc1[]{0xB0, 0, 3}, cc2[]{0xB0, 32, 4}, cc3[]{0xB0, 0, 9};
        const uint8_t pc[]{0xC0, 5};
        const uint8_t off[]{0x99, 36, 0};
        check(source->inject(cc1, 3, app_engine_clock_ns()));
        check(source->inject(cc2, 3, app_engine_clock_ns()));
        check(source->inject(pc, 2, app_engine_clock_ns()));
        check(source->inject(cc3, 3, app_engine_clock_ns()));
        check(source->inject(off, 3, app_engine_clock_ns()));
        allocations = scope.allocations();
    }
    check(allocations == 0);
    const auto events = capture.drain();
    check(events.size() == 4);
    check(events[0]["kind"] == "cc" && events[0]["controller"] == 32 && events[0]["value"] == 4);
    check(events[1]["kind"] == "pc" && events[1]["program"] == 5);
    check(events[2]["kind"] == "cc" && events[2]["controller"] == 0 && events[2]["value"] == 9);
    check(events[3]["kind"] == "noteOff" && events[3]["channel"] == 10 &&
          events[3]["note"] == 36 && events[3]["velocity"] == 0);
    for (const auto &event : events)
        check(event["deviceId"] == endpoints[0].name + "|" + endpoints[0].system_name &&
              event["t"].is_number_unsigned());
    check(capture.status()["dropped"] == Json({{"fifo", 0}, {"latest", 0}, {"oversize", 0}}));

    // Exactly 300 FIFO arrivals without draining: reject the newest 44.
    {
        allocation_watch::ThreadScope scope;
        for (unsigned i = 0; i < 300; ++i) {
            const uint8_t pc[]{uint8_t(0xC0 | (i / 128)), uint8_t(i % 128)};
            check(source->inject(pc, 2, app_engine_clock_ns()));
        }
        allocations = scope.allocations();
    }
    check(allocations == 0);
    const auto fifo = capture.drain();
    check(fifo.size() == 256);
    for (unsigned i = 0; i < fifo.size(); ++i)
        check(fifo[i]["kind"] == "pc" && fifo[i]["program"] == i % 128 &&
              fifo[i]["channel"] == i / 128 + 1);
    check(capture.status()["dropped"]["fifo"] == 44);
    // The 128 shared latest keys are a hard bound, not an eviction cache.
    for (unsigned i = 0; i < 128; ++i) {
        const uint8_t cc[]{0xB0, uint8_t(i), 1};
        check(source->inject(cc, 3, app_engine_clock_ns()));
    }
    const uint8_t extra[]{0xB1, 0, 2}, update[]{0xB0, 0, 99};
    check(source->inject(extra, 3, app_engine_clock_ns()));
    check(source->inject(update, 3, app_engine_clock_ns()));
    const auto latest = capture.drain();
    check(latest.size() == 128 && latest.back()["controller"] == 0 && latest.back()["value"] == 99);
    check(capture.status()["dropped"]["latest"] == 1);
    capture.configure({}, false);
    check(source->inject(initial, 3, app_engine_clock_ns()));
    check(capture.drain().empty() && capture.status().is_null());
    fake.close(endpoints[0]);
}

// P1-e stream-only OSC types must not broaden the graph codec. Validate
// the whole bundle before either ingress consumer sees a child.
void controller_stream_osc_codec() {
    using namespace wirescape::osc;
    const uint8_t simple[]{'/', 'x', 0, 0, ',', 'i', 0, 0, 0, 0, 0, 7};
    const uint8_t wide[]{
        '/', 'w', 0, 0, ',', 'h', 'd', 'T', 0, 0, 0, 0,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xd6, // -42 signed int64
        0x3f, 0xd0, 0, 0, 0, 0, 0, 0                     // 0.25 binary64
    };
    std::array<uint8_t, 16 + 4 + sizeof(simple) + 4 + sizeof(wide)> bundle{};
    std::memcpy(bundle.data(), "#bundle", 7);
    size_t at = 16;
    put32(bundle.data() + at, sizeof(simple)); at += 4;
    std::memcpy(bundle.data() + at, simple, sizeof(simple)); at += sizeof(simple);
    put32(bundle.data() + at, sizeof(wide)); at += 4;
    std::memcpy(bundle.data() + at, wide, sizeof(wide));
    unsigned delivered = 0;
    check(!parse(bundle.data(), bundle.size(), [&](const Message &) { ++delivered; }));
    check(delivered == 0); // exact existing graph behavior
    uint64_t allocations;
    {
        allocation_watch::ThreadScope scope;
        check(parse_controller(bundle.data(), bundle.size(), [&](const Message &message, bool legacy_packet) {
            check(!legacy_packet);
            if (delivered++ == 0)
                check(message.address == "/x" && message.arguments[0].integer == 7);
            else {
                check(message.address == "/w" && message.count == 3);
                check(message.arguments[0].type == 'h' && message.arguments[0].wide_integer == -42);
                check(message.arguments[1].type == 'd' && message.arguments[1].wide_real == 0.25);
                check(message.arguments[2].type == 'T');
            }
        }));
        allocations = scope.allocations();
    }
    check(delivered == 2 && allocations == 0);
    delivered = 0;
    check(!parse_controller(bundle.data(), bundle.size() - 4, [&](const Message &, bool) { ++delivered; }));
    check(delivered == 0); // no partial stream capture from malformed tree
    check(parse_controller(simple, sizeof(simple), [&](const Message &, bool legacy_packet) {
        check(legacy_packet); ++delivered;
    }));
    check(delivered == 1);

    // Decode actual mixed wire tags to the same bounded capture used by
    // the future worker hook. Non-finite or nonnumeric args are skipped,
    // not converted to JSON null, and later numeric args fill free slots.
    ControllerStream capture;
    capture.configure({"osc"}, true);
    Message mixed;
    mixed.address = "/mixed";
    mixed.count = 8;
    mixed.arguments[0].type = 'h';
    mixed.arguments[0].wide_integer = INT64_C(-9007199254740993);
    mixed.arguments[1].type = 'f';
    mixed.arguments[1].real = std::numeric_limits<float>::quiet_NaN();
    mixed.arguments[2].type = 's';
    mixed.arguments[3].type = 'd';
    mixed.arguments[3].wide_real = 0.25;
    mixed.arguments[4].type = 'T';
    mixed.arguments[5].type = 'F';
    mixed.arguments[6].type = 'i';
    mixed.arguments[6].integer = 5;
    mixed.arguments[7].type = 'N';
    {
        allocation_watch::ThreadScope scope;
        capture.osc_message(9000, mixed, false, false);
        allocations = scope.allocations();
    }
    check(allocations == 0);
    const auto events = capture.drain();
    check(events.size() == 1 && events[0]["more"] == true);
    check(events[0]["args"] == Json::array({INT64_C(-9007199254740993), 0.25, 1, 0}));
}

// P1-e: direct capture boundary before the worker hook is granted.
// One shared capacity, exact integer OSC args, full address, no JSON
// serialization failure on a malformed network address.
void controller_stream_osc_capture() {
    ControllerStream capture;
    capture.configure({"cc", "osc"}, true);
    using Number = ControllerStream::Number;
    const std::array<Number, 4> args{{
        {INT64_C(9007199254740993), 0, false}, {0, 0.25, true},
        {1, 0, false}, {0, 0, false}
    }};
    capture.osc(9000, "/same", true, false, args, 4, true);
    capture.osc(9001, "/same", false, false, args, 4, false);
    capture.osc(9000, "/disabled", false, true, args, 4, false);
    const std::string oversized = "/" + std::string(128, 'a');
    capture.osc(9000, oversized, false, false, args, 4, false);
    const std::string invalid = std::string("/") + char(0xff);
    capture.osc(9000, invalid, false, false, args, 4, false);
    auto first = capture.drain();
    check(first.size() == 2);
    check(first[0]["port"] == 9000 && first[1]["port"] == 9001);
    check(first[0]["args"][0].get<int64_t>() == INT64_C(9007199254740993));
    check(first[0]["args"][1] == 0.25 && first[0]["more"] == true);
    check(!first[1].contains("more") && first[0]["matched"] == true && first[1]["matched"] == false);
    check(!first.dump().empty());
    check(capture.status()["dropped"]["oversize"] == 1);
    // The 128 latest keys are shared between MIDI and OSC, not 128 per kind.
    for (unsigned i = 0; i < 127; ++i) {
        const uint8_t cc[]{0xB0, uint8_t(i), 1};
        capture.midi("A", "a", cc, sizeof(cc));
    }
    capture.osc(9000, "/first", true, false, args, 1, false);
    capture.osc(9000, "/extra", true, false, args, 1, false);
    capture.osc(9000, "/first", true, false, args, 2, false);
    auto second = capture.drain();
    check(second.size() == 128 && second.back()["address"] == "/first");
    check(second.back()["args"].size() == 2 && capture.status()["dropped"]["latest"] == 1);
    capture.configure({"osc"}, false);
    capture.osc(9000, "/unmatched", false, false, args, 0, false);
    capture.osc(9000, "/matched", true, false, args, 0, false);
    auto third = capture.drain();
    check(third.size() == 1 && third[0]["address"] == "/matched");
    capture.configure({}, false);
    check(capture.status().is_null());
    capture.configure({"osc"}, true);
    check(capture.drain().empty() && capture.status()["dropped"]["latest"] == 1);
}

// All 16 permitted MIDI endpoint writers compete for the same shared
// capture capacity. One owner per distinct device ID, no callback lock.
void controller_stream_parallel_ingress() {
    ControllerStream capture;
    capture.configure({"cc", "pc"}, false);
    std::array<std::thread, 16> writers;
    std::array<uint64_t, 16> allocations{};
    std::array<std::string, 16> names;
    std::atomic<bool> start{false};
    for (unsigned i = 0; i < writers.size(); ++i) {
        names[i] = "device-" + std::to_string(i);
        writers[i] = std::thread([&, i] {
            while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
            allocation_watch::ThreadScope scope;
            for (unsigned j = 0; j < 16; ++j) {
                const uint8_t pc[]{0xC0, uint8_t(j)};
                const uint8_t cc[]{0xB0, uint8_t(j % 8), uint8_t(j)};
                capture.midi(names[i], "test", pc, sizeof(pc));
                capture.midi(names[i], "test", cc, sizeof(cc));
            }
            allocations[i] = scope.allocations();
        });
    }
    start.store(true, std::memory_order_release);
    for (auto &writer : writers) writer.join();
    const auto events = capture.drain();
    check(events.size() == 384);
    check(capture.status()["dropped"] == Json({{"fifo", 0}, {"latest", 0}, {"oversize", 0}}));
    std::map<std::string, int> next_program;
    std::map<std::string, unsigned> cc_count;
    for (const auto &event : events) {
        const auto device = event["deviceId"].get<std::string>();
        if (event["kind"] == "pc") check(event["program"] == next_program[device]++);
        else {
            check(event["kind"] == "cc");
            check(event["value"].get<unsigned>() == event["controller"].get<unsigned>() + 8);
            ++cc_count[device];
        }
    }
    for (unsigned i = 0; i < writers.size(); ++i) {
        const auto id = names[i] + "|test";
        check(allocations[i] == 0 && next_program[id] == 16 && cc_count[id] == 8);
    }
}

// A110: the real Service owns the authoritative admission bit. A backend
// that throws before joining may still invoke its callback into retained
// storage; the new controller stream must not report that callback.
void controller_stream_quiesced_midi() {
    using namespace wirescape::midi;
    struct LateBackend : Backend {
        Endpoint endpoint{"Late MIDI", "test:late"};
        Callback callback{};
        bool close_fails = false;
        std::vector<Endpoint> endpoints() override { return {endpoint}; }
        bool open(const Endpoint &, Callback cb) override { callback = cb; return true; }
        void close(const Endpoint &) override {
            if (close_fails) throw std::runtime_error("test close fault");
            callback = {};
        }
        void emit(uint8_t value) {
            const uint8_t cc[]{0xB0, 7, value};
            callback.message(callback.context, cc, sizeof(cc), app_engine_clock_ns());
        }
    };
    auto late = std::make_unique<LateBackend>();
    auto *source = late.get();
    ObservedMidi observed(false, false, std::move(late));
    Service service(observed, {});
    check(service.enable({source->endpoint.name, source->endpoint.system_name}));
    service.poll();
    auto &capture = observed.controller_stream();
    capture.configure({"cc"}, false);
    source->emit(1);
    auto first = capture.drain();
    check(first.size() == 1 && first[0]["value"] == 1);
    source->close_fails = true;
    bool threw = false;
    try { service.stop(); } catch (const std::exception &) { threw = true; }
    check(threw);
    source->emit(2); // deliberately late callback after Service accepting=false
    const auto quiesced = capture.drain();
    source->close_fails = false;
    service.stop(); // close/join before destruction, even if the assertion fails
    check(quiesced.empty());
}

// A110: actual loopback ingress into a Session, with a real occupied
// Transport writer slot. Commit a graph before releasing that slot;
// the pending old-filter event must be discarded and counted once.
void controller_stream_graph_commit() {
#ifdef _WIN32
    WSADATA data{};
    check(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    struct SocketCleanup { ~SocketCleanup() { WSACleanup(); } } cleanup;
    using Socket = SOCKET;
    constexpr Socket invalid = INVALID_SOCKET;
    auto close_socket = [](Socket fd) { closesocket(fd); };
#else
    using Socket = int;
    constexpr Socket invalid = -1;
    auto close_socket = [](Socket fd) { close(fd); };
#endif
    struct OwnedSocket {
        Socket fd;
        decltype(close_socket) closer;
        ~OwnedSocket() { if (fd != invalid) closer(fd); }
    };
    OwnedSocket reserve{socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), close_socket};
    check(reserve.fd != invalid);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    check(bind(reserve.fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0);
#ifdef _WIN32
    int size = sizeof(address);
#else
    socklen_t size = sizeof(address);
#endif
    check(getsockname(reserve.fd, reinterpret_cast<sockaddr *>(&address), &size) == 0);
    const uint16_t port = ntohs(address.sin_port);
    close_socket(reserve.fd); reserve.fd = invalid;
    OwnedSocket sender{socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), close_socket};
    check(sender.fd != invalid && port != 0);

    Options options;
    options.null_audio = true;
    options.settings.clear(); // no physical devices or preferences write
    Session session(options);
    session.start();
    const Json patch = {{"format", "wirescape.native.patch"}, {"version", 2},
        {"modules", Json::array({{{"id", 1}, {"module", "essentials.output"}},
            {{"id", 9}, {"module", "osc.in"}, {"config", {{"port", port},
                {"rows", Json::array({{{"pattern", "/x"}, {"enabled", true}}})}}}}})},
        {"connections", Json::array()}};
    auto call = [&](Json command) {
        command["v"] = 0; command["id"] = "controller-commit";
        auto result = session.reply({std::move(command), {}, {}});
        if (result["ok"] != true) throw std::runtime_error(result.dump());
        return result;
    };
    const auto first_gen = call({{"type", "loadGraph"}, {"patch", patch}})["gen"];
    call({{"type", "controllerStream"}, {"kinds", Json::array({"osc"})}});
    auto send = [&] {
        const char packet[]{'/', 'x', 0, 0, ',', 'i', 0, 0, 0, 0, 0, 7};
        check(sendto(sender.fd, packet, int(sizeof(packet)), 0,
                     reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == int(sizeof(packet)));
    };
    auto received = [&] {
        const auto status = session.status();
        const auto &routes = status["status"]["osc"]["routes"];
        return !routes.empty() && (routes[0]["received"].get<uint64_t>() +
                                    routes[0]["enqueue_dropped"].get<uint64_t>()) != 0;
    };
    auto wait_ingress = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!received() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        check(received());
    };
    std::istringstream input("");
    std::ostringstream output;
    Transport held(input, output);
    held.send({{"type", "controller"}, {"gen", first_gen}, {"probe", true}}, true);
    check(!held.controller_available());
    send(); wait_ingress();
    const auto next_gen = call({{"type", "loadGraph"}, {"patch", patch}})["gen"];
    check(next_gen != first_gen);
    held.start(); held.finish();
    check(held.controller_available());
    check(session.controller().is_null());
    check(session.status()["status"]["controller"]["dropped"]["latest"] == 1);
    send(); wait_ingress();
    Json current;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    do {
        current = session.controller();
        if (!current.is_null()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < deadline);
    check(current["gen"] == next_gen && current["events"].size() == 1 &&
          current["events"][0]["address"] == "/x" && current["events"][0]["matched"] == true);
    session.shutdown();
}

void d5_phase_deadline_regression() {
    using Clock = std::chrono::steady_clock;
    using Ms = std::chrono::milliseconds;
    using Ns = std::chrono::nanoseconds;
    const Ms period{512};               // 4096 frames at 8000 Hz
    const auto gap_budget = 3 * period; // same long-block budget as production
    const Clock::time_point first_fade = Clock::time_point(Ms{1000000});
    const auto since_epoch = std::chrono::duration_cast<Ns>(first_fade.time_since_epoch());
    const auto first_ns = uint64_t(since_epoch.count());
    const auto actual_deadline = d5_gap_deadline(first_ns, gap_budget);
    check(actual_deadline == first_fade + gap_budget);
    for (const auto wait_before_fade : {Ms{1}, period - Ms{1}}) {
        const auto request = first_fade - wait_before_fade;
        const auto fade_in = first_fade + 2 * period + Ms{10};
        check(fade_in < actual_deadline);
        if (wait_before_fade == period - Ms{1}) {
            check(fade_in > request + gap_budget); // fails the old request-origin clock
        } else {
            check(fade_in < request + gap_budget);
        }
        // The unchanged bounded request/mute watchdog still expires independently.
        check(request + gap_budget < actual_deadline);
    }
    check(first_fade + gap_budget + Ns{1} > actual_deadline); // late fade-in refuses
    check(d5_gap_deadline(first_ns, Ms{150}) == first_fade + Ms{150});
    check(first_fade + Ms{151} > d5_gap_deadline(first_ns, Ms{150}));
}

void sink_wait_deadline_regression() {
    using Clock = std::chrono::steady_clock;
    using Ns = std::chrono::nanoseconds;
    using Us = std::chrono::microseconds;
    const Clock::time_point zero{};
    const auto deadline = zero + Ns(5333333); // 256 frames / 48 kHz, rounded to nanoseconds
    check(sink_due_100ns(zero, zero) == 0);
    check(sink_due_100ns(zero, zero + Ns(1)) == -1);
    check(sink_due_100ns(zero, zero + Ns(100)) == -1);
    check(sink_due_100ns(zero, zero + Ns(101)) == -2);
    check(sink_due_100ns(zero, deadline) == -53334);

    // A timer signalled early must be rearmed for the same absolute deadline,
    // not let the next render start early or drift the periodic schedule.
    auto now = zero;
    unsigned arms = 0;
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    const auto reached = sink_wait_until(
        deadline, [&] { return now; },
        [&](int64_t due) {
            ++arms;
            if (arms == 1) {
                check(due == -53334);
                now = zero + Us(5000);
            } else {
                check(arms == 2 && due == -3334);
                now = deadline;
            }
            return SinkWaitResult::deadline;
        });
    check(reached == SinkWaitResult::deadline && arms == 2 && now == deadline);

    // A stop signal interrupts a long-block wait without waiting for the timer;
    // an unavailable kernel timer delegates to the existing CV fallback.
    arms = 0;
    const auto stopped = sink_wait_until(
        zero + Us(512000), [&] { return zero; },
        [&](int64_t due) {
            check(due == -5120000);
            ++arms;
            return SinkWaitResult::stopped;
        });
    check(stopped == SinkWaitResult::stopped && arms == 1);
    const auto unavailable =
        sink_wait_until(deadline, [&] { return zero; }, [&](int64_t) { return SinkWaitResult::unavailable; });
    check(unavailable == SinkWaitResult::unavailable);
    arms = 0;
    const auto early_storm = sink_wait_until(
        deadline, [&] { return zero; },
        [&](int64_t due) {
            check(due == -53334);
            ++arms;
            return SinkWaitResult::deadline;
        });
    check(early_storm == SinkWaitResult::unavailable && arms == 16);
    arms = 0;
    const auto overdue = sink_wait_until(
        zero, [&] { return zero + Us(1); },
        [&](int64_t) {
            ++arms;
            return SinkWaitResult::unavailable;
        });
    check(overdue == SinkWaitResult::deadline && arms == 0);
    allocation_watch::enabled.store(false);
    check(allocation_watch::count.load() == 0);
}

// A112: retain the control-port marker through the held writer window.
// Ordinary unmatched and disabled patch rows remain excluded, and the
// stale-generation rule still applies to control-port OSC.
void controller_stream_control_port() {
    ControllerStream capture;
    capture.configure({"osc"}, true);
    std::array<ControllerStream::Number, 4> args{};
    capture.osc(9000, "/control", false, false, args, 0, false, 7, true);
    capture.osc(9001, "/ordinary", false, false, args, 0, false, 7);
    capture.configure({"osc"}, false);
    auto events = capture.drain(7);
    check(events.size() == 1 && events[0]["address"] == "/control" &&
          events[0]["matched"] == false && !events[0].contains("control_port"));
    capture.osc(9000, "/control", false, true, args, 0, false, 7, true);
    capture.osc(9001, "/ordinary", false, false, args, 0, false, 7);
    capture.osc(9001, "/disabled", false, true, args, 0, false, 7);
    events = capture.drain(7);
    check(events.size() == 1 && events[0]["address"] == "/control" &&
          events[0]["matched"] == false);
    capture.osc(9000, "/stale", false, false, args, 0, false, 7, true);
    check(capture.drain(8).empty());
    check(capture.status()["dropped"]["latest"] == 1);
    capture.configure({}, false);
    capture.osc(9000, "/off", false, false, args, 0, false, 8, true);
    check(capture.drain(8).empty() && capture.status().is_null());
}

// A174 / 0029 J3b: the catalogue lists a readout table only when the engine accepts it, and
// sends only schema-valid display hints. Test-only static descriptors.
void readout_catalogue_bounds() {
    using wirescape::document::telemetry::readout_catalogue;
    using wirescape::document::telemetry::readout_count;
    using wirescape::document::telemetry::Json;
    const auto make = [](ws2_descriptor &d, const ws2_readout *table, uint32_t count) {
        d = {};
        d.struct_size = static_cast<uint32_t>(sizeof(ws2_descriptor));
        d.readouts = table;
        d.readout_count = count;
    };
    static const ws2_readout valid[] = {
        {sizeof(ws2_readout), "level", "Level", "", 0.f, 1.f, 1, 2},
        {sizeof(ws2_readout), "blocks", "Blocks", "", 0.f, 1e9f, 2, 0},
    };
    // A valid table: the same list as before the bounds (exact values).
    ws2_descriptor d{};
    make(d, valid, 2);
    const Json expected = Json::array({{{"id", "level"}, {"name", "Level"}, {"unit", ""}, {"minimum", 0.0},
                                        {"maximum", 1.0}, {"hint", 1}, {"decimals", 2}},
                                       {{"id", "blocks"}, {"name", "Blocks"}, {"unit", ""}, {"minimum", 0.0},
                                        {"maximum", 1e9}, {"hint", 2}, {"decimals", 0}}});
    check(readout_count(&d) == 2);
    check(readout_catalogue(&d) == expected);

    // Refused tables: no readouts, and the same count for plan().
    static const char *const ids[] = {"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8"};
    ws2_readout nine[9];
    for (uint32_t i = 0; i < 9; ++i) nine[i] = {sizeof(ws2_readout), ids[i], "N", "", 0.f, 1.f, 0, 0};
    const ws2_readout null_id[] = {{sizeof(ws2_readout), nullptr, "Name", "", 0.f, 1.f, 0, 0}};
    const ws2_readout duplicate[] = {{sizeof(ws2_readout), "level", "A", "", 0.f, 1.f, 0, 0},
                                     {sizeof(ws2_readout), "level", "B", "", 0.f, 1.f, 0, 0}};
    const ws2_readout short_entry[] = {{sizeof(ws2_readout) - 1, "level", "Level", "", 0.f, 1.f, 0, 0}};
    static const std::string long_name(257, 'x');
    const ws2_readout long_id[] = {{sizeof(ws2_readout), long_name.c_str(), "Level", "", 0.f, 1.f, 0, 0}};
    const struct {
        const char *name;
        const ws2_readout *table;
        uint32_t count;
    } refused[] = {{"count 9", nine, 9}, {"null id", null_id, 1}, {"duplicate id", duplicate, 2},
                   {"short struct_size", short_entry, 1}};
    for (const auto &c : refused) {
        make(d, c.table, c.count);
        check(readout_count(&d) == 0);
        check(readout_catalogue(&d).empty());
    }
    // An id over the schema bound: the engine accepts the table (taps stay), the catalogue omits it.
    make(d, long_id, 1);
    check(readout_count(&d) == 1);
    check(readout_catalogue(&d).empty());
    // A descriptor whose struct_size stops before the table has no readouts at all.
    make(d, valid, 2);
    d.struct_size = static_cast<uint32_t>(offsetof(ws2_descriptor, readouts));
    check(readout_count(&d) == 0);
    check(readout_catalogue(&d).empty());

    // Out-of-range display hints: decimals at most 16; non-finite minimum/maximum become 0 and 1.
    const ws2_readout hints[] = {
        {sizeof(ws2_readout), "wide", "Wide", "Hz", std::numeric_limits<float>::quiet_NaN(),
         std::numeric_limits<float>::infinity(), 7, 20},
    };
    make(d, hints, 1);
    check(readout_count(&d) == 1);
    const Json bounded = readout_catalogue(&d);
    check(bounded.size() == 1);
    check(bounded[0]["minimum"] == 0.0);
    check(bounded[0]["maximum"] == 1.0);
    check(bounded[0]["hint"] == 0);
    check(bounded[0]["decimals"] == 16);
    check(bounded[0]["unit"] == "Hz");
    for (const auto &r : bounded) check(r.dump().find("null") == std::string::npos);
}

// --output-channels and audio.outputChannels (OUT-N).
void output_channels_options() {
    const auto dir = std::filesystem::temp_directory_path() / "ws_out_channels_opts";
    std::filesystem::create_directories(dir);
    const auto file = (dir / "settings.json").string();
    auto write = [&](const std::string &text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; };
    auto parse = [&](std::vector<std::string> args) {
        args.insert(args.begin(), "wirescape-engine");
        args.push_back("--settings");
        args.push_back(file);
        std::vector<char *> argv;
        for (auto &a : args) argv.push_back(a.data());
        return parse_options(int(argv.size()), argv.data()).output_channels;
    };
    auto refused = [&](std::vector<std::string> args) {
        try { parse(std::move(args)); } catch (const std::exception &) { return true; }
        return false;
    };
    std::filesystem::remove(file);
    check(parse({}) == 2);
    check(parse({"--output-channels", "4"}) == 4);
    check(parse({"--output-channels", "16"}) == 16);
    check(refused({"--output-channels", "1"}));
    check(refused({"--output-channels", "17"}));
    check(refused({"--output-channels", "x"}));
    check(refused({"--output-channels", "-4"}));
    check(refused({"--output-channels"}));
    write(R"({"audio":{"outputChannels":4}})");
    check(parse({}) == 4);
    check(parse({"--output-channels", "6"}) == 6); // the flag wins
    for (const char *bad : {"1", "17", "\"4\"", "4.5"}) {
        write(std::string(R"({"audio":{"outputChannels":)") + bad + "}}");
        check(parse({}) == 2);
    }
    std::filesystem::remove_all(dir);
}

// setOutputChannels under --null-audio: accepted and persisted, nothing opened,
// gen unchanged; the next launch reads it and --output-channels still wins.
void set_output_channels_null_audio() {
    const auto dir = std::filesystem::temp_directory_path() / "ws_set_out_channels";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = (dir / "settings.json").string();
    std::ofstream(file, std::ios::binary | std::ios::trunc) << R"({"audio":{"sampleRate":48000},"owner":"kept"})";
    auto parse = [&](std::vector<std::string> args) {
        args.insert(args.begin(), "wirescape-engine");
        args.push_back("--null-audio");
        args.push_back("--settings");
        args.push_back(file);
        std::vector<char *> argv;
        for (auto &a : args) argv.push_back(a.data());
        return parse_options(int(argv.size()), argv.data());
    };
    auto saved = [&] {
        std::ifstream in(file, std::ios::binary);
        return Json::parse(in);
    };
    {
        Session session(parse({}));
        session.start();
        auto call = [&](Json channels) {
            return session.reply({{{"v", 0}, {"id", "ch"}, {"type", "setOutputChannels"}, {"channels", channels}}, {}, {}});
        };
        const auto gen = session.status()["gen"];
        const auto ok = call(6);
        check(ok["ok"] == true && !ok.contains("result") && ok["gen"] == gen);
        check(!session.status()["status"]["audio"].contains("outputChannels")); // nothing opened
        auto prefs = saved();
        check(prefs["audio"]["outputChannels"] == 6 && prefs["audio"]["sampleRate"] == 48000 && prefs["owner"] == "kept");
        for (const Json &bad : {Json(1), Json(17), Json("4"), Json(4.5)}) {
            const auto refused = call(bad);
            check(refused["ok"] == false && refused["code"] == "invalid");
        }
        check(saved()["audio"]["outputChannels"] == 6); // refusals never persist
        check(call(6)["ok"] == true);                   // same value: no-op
        session.shutdown();
    }
    check(parse({}).output_channels == 6);                              // next launch
    check(parse({"--output-channels", "3"}).output_channels == 3);     // the flag wins
    std::filesystem::remove_all(dir);
}

// setOutputGain (workshop output-level): validated, persisted, live value set, gen unchanged; status reports
// outputGainDb only when it is not 0; the next session restores it; bad stored values mean 0 dB.
void set_output_gain_null_audio() {
    const auto dir = std::filesystem::temp_directory_path() / "ws_set_out_gain";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = (dir / "settings.json").string();
    std::ofstream(file, std::ios::binary | std::ios::trunc) << R"({"audio":{"sampleRate":48000},"owner":"kept"})";
    auto parse = [&] {
        std::vector<std::string> args{"wirescape-engine", "--null-audio", "--settings", file};
        std::vector<char *> argv;
        for (auto &a : args) argv.push_back(a.data());
        return parse_options(int(argv.size()), argv.data());
    };
    auto saved = [&] {
        std::ifstream in(file, std::ios::binary);
        return Json::parse(in);
    };
    {
        Session session(parse());
        session.start();
        check(std::abs(ws_output_gain_target.load() - 1.f) < 1e-6f); // unity by default
        check(!session.status()["status"]["audio"].contains("outputGainDb"));
        auto call = [&](Json db) {
            return session.reply({{{"v", 0}, {"id", "g"}, {"type", "setOutputGain"}, {"db", db}}, {}, {}});
        };
        const auto gen = session.status()["gen"];
        const auto ok = call(-6.5);
        check(ok["ok"] == true && !ok.contains("result") && ok["gen"] == gen);
        check(std::abs(ws_output_gain_target.load() - ws_output_gain_from_db(-6.5)) < 1e-6f);
        check(session.status()["status"]["audio"]["outputGainDb"] == -6.5);
        auto prefs = saved();
        check(prefs["audio"]["outputGainDb"] == -6.5 && prefs["audio"]["sampleRate"] == 48000 && prefs["owner"] == "kept");
        for (const Json &bad : {Json(-41), Json(12.5), Json("3"), Json(nullptr)}) {
            const auto refused = call(bad);
            check(refused["ok"] == false && refused["code"] == "invalid");
        }
        check(saved()["audio"]["outputGainDb"] == -6.5); // refusals never persist
        check(std::abs(ws_output_gain_target.load() - ws_output_gain_from_db(-6.5)) < 1e-6f);
        session.shutdown();
    }
    {
        Session session(parse()); // next launch restores it
        check(std::abs(ws_output_gain_target.load() - ws_output_gain_from_db(-6.5)) < 1e-6f);
        session.shutdown();
    }
    std::ofstream(file, std::ios::binary | std::ios::trunc) << R"({"audio":{"outputGainDb":40}})";
    {
        Session session(parse()); // out of range: 0 dB
        check(std::abs(ws_output_gain_target.load() - 1.f) < 1e-6f);
        session.shutdown();
    }
    std::filesystem::remove_all(dir);
}

// --asio-diagnose gating and the pure report builder (#1353).
void asio_diagnose_gating() {
    const auto dir = std::filesystem::temp_directory_path() / "ws_asio_diag_opts";
    std::filesystem::create_directories(dir);
    const auto file = (dir / "settings.json").string();
    auto parse = [&](std::vector<std::string> args) {
        args.insert(args.begin(), "wirescape-engine");
        args.push_back("--settings");
        args.push_back(file);
        std::vector<char *> argv;
        for (auto &a : args) argv.push_back(a.data());
        return parse_options(int(argv.size()), argv.data());
    };
    auto refused = [&](std::vector<std::string> args) {
        try { parse(std::move(args)); } catch (const std::exception &) { return true; }
        return false;
    };
    check(refused({"--asio-diagnose"}));
    check(refused({"--asio-diagnose", "--null-audio"}));
    check(refused({"--asio-diagnose", "--confirm-audio", "--null-audio"}));
    check(parse({"--asio-diagnose", "--confirm-audio"}).asio_diagnose);
    check(!parse({"--confirm-audio"}).asio_diagnose);
}
void asio_report_builder() {
    using namespace wirescape::audio;
    AsioReportInput in;
    in.thread = "MTA";
    in.portaudio_current = {true, 0, 0, {"ASIO4ALL v2"}};
    in.portaudio_sta = {true, 0, -10000, {"ASIO4ALL v2", "FlexASIO"}};
    AsioDriverRecord nokey; // registry key with no CLSID
    nokey.name = "Broken";
    AsioDriverRecord nodll; // DLL path missing
    nodll.name = "NoDll"; nodll.has_clsid = true; nodll.clsid = "{AAAA}";
    nodll.has_inproc = true; nodll.inproc_path = "C:\\x\\a.dll";
    AsioDriverRecord failed; // cocreate failed, then works on STA, then ASIOInit false with message
    failed.name = "Flex\"ASIO"; failed.has_clsid = true; failed.clsid = "{BBBB}";
    failed.has_inproc = true; failed.inproc_path = "C:\\f.dll"; failed.inproc_exists = true;
    failed.threading_model = "Apartment";
    failed.current = {"MTA", true, int32_t(0x80004002u), false, false, ""};
    failed.sta = {"STA", true, 0, true, false, std::string("bad \xff byte \xe2\x82")};
    in.drivers = {nokey, nodll, failed};
    const auto text = build_asio_report(in);
    const auto j = nlohmann::json::parse(text); // valid strict JSON, valid UTF-8
    check(j["asio"] == "diagnose" && j["thread"] == "MTA");
    check(j["portaudio_current"]["asio_devices"].size() == 1);
    check(j["portaudio_sta"]["terminate"] == -10000 && j["portaudio_sta"]["asio_devices"].size() == 2);
    check(j["drivers"].size() == 3);
    const auto &a = j["drivers"][0];
    check(a["clsid"].is_null() && a["inproc_path"].is_null() && a["current"]["cocreate_hresult"].is_null());
    check(a["inproc_exists"] == false && a["threading_model"].is_null());
    const auto &b = j["drivers"][1];
    check(b["inproc_exists"] == false && b["inproc_path"] == "C:\\x\\a.dll");
    const auto &c = j["drivers"][2];
    check(c["name"] == "Flex\"ASIO" && c["threading_model"] == "Apartment");
    check(c["current"]["cocreate_hresult"] == "0x80004002" && !c["current"].contains("asio_init"));
    check(c["sta"]["cocreate_hresult"] == "0x00000000" && c["sta"]["asio_init"] == false);
    check(c["sta"]["error_message"] == "bad ? byte ??");
}
#ifndef _WIN32
void asio_unsupported_elsewhere() {
    check(wirescape::audio::run_asio_diagnose("") == "{\"asio\":\"unsupported\"}");
}
#endif

int run_tests() {
    asio_diagnose_gating();
    asio_report_builder();
#ifndef _WIN32
    asio_unsupported_elsewhere();
#endif
    output_channels_options();
    set_output_channels_null_audio();
    set_output_gain_null_audio();
    readout_catalogue_bounds();
    controller_stream_control_port();
    midi_learn_observation();
    controller_stream_midi_observation();
    controller_stream_osc_codec();
    controller_stream_osc_capture();
    controller_stream_parallel_ingress();
    controller_stream_quiesced_midi();
    controller_stream_graph_commit();
    RenderHistogram histogram;
    check(histogram.percentile(50) == 0);
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    for (int percent = 0; percent < 100; ++percent) histogram.record(percent + 0.5, false);
    histogram.record(255.25, true);
    histogram.observe_faults(0);
    histogram.observe_faults(2);
    histogram.observe_faults(2); // a repeated sample is not another fault
    histogram.observe_faults(3);
    histogram.observe_faults(0); // new graph's counter restarted
    histogram.observe_faults(1);
    allocation_watch::enabled.store(false);
    check(histogram.faults == 4);
    check(allocation_watch::count.load() == 0);
    check(histogram.blocks == 101 && histogram.overruns == 1);
    check(histogram.bins[0] == 1 && histogram.bins[199] == 0 && histogram.bins[200] == 1);
    check(histogram.percentile(50) == 50 && histogram.percentile(99) == 99);
    check(histogram.percentile(100) == 200 && histogram.max_percent == 255.25);

    // Synthetic absolute deadlines prove equality, delayed wakes, long renders,
    // and catch-up blocks without relying on host scheduling or sleeping.
    RenderHistogram timing;
    using Clock = std::chrono::steady_clock;
    using Us = std::chrono::microseconds;
    const Clock::time_point zero{};
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    timing.record_timing(100, zero, zero + Us(100), zero, zero + Us(100));
    timing.record_timing(1, zero + Us(201), zero + Us(202), zero + Us(100), zero + Us(200));
    timing.record_timing(101, zero + Us(200), zero + Us(301), zero + Us(200), zero + Us(300));
    timing.record_timing(1, zero + Us(500), zero + Us(501), zero + Us(300), zero + Us(400));
    allocation_watch::enabled.store(false);
    check(allocation_watch::count.load() == 0);
    check(timing.blocks == 4 && timing.overruns == 3);
    check(timing.overrun_render_count == 1 && timing.overrun_render_max_us == 101);
    check(timing.overrun_wake_count == 2 && timing.overrun_wake_max_us == 200);

    sink_wait_deadline_regression();
    d5_phase_deadline_regression();
    midi_hotplug_observation();
    for (const auto &bad : {"{\"x\":1,\"x\":2}", "{\"x\":{\"y\":1,\"y\":2}}", "[]"}) {
        bool refused = false;
        try {
            strict_json(bad);
        } catch (...) {
            refused = true;
        }
        check(refused);
    }
    std::string boundary = "{\"x\":" + std::string(63, '[') + "0" + std::string(63, ']') + "}";
    check(strict_json(boundary).is_object());
    bool too_deep = false;
    try {
        strict_json("{\"x\":" + std::string(64, '[') + "0" + std::string(64, ']') + "}");
    } catch (...) {
        too_deep = true;
    }
    check(too_deep);
    std::ostringstream source;
    for (int i = 0; i < 257; ++i) source << "{\"v\":0,\"id\":\"q" << i << "\",\"type\":\"panic\"}\n";
    std::istringstream input(source.str());
    std::ostringstream output;
    Transport transport(input, output);
    transport.start();
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (transport.pending() < PendingLimit && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
    check(transport.pending() == PendingLimit);
    // Reader has parsed the 257th command while the control executor is stalled.
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    for (int i = 0; i < 257; ++i) {
        Request request;
        check(transport.next(request, std::chrono::seconds(5)));
        check(request.value["id"] == "q" + std::to_string(i));
        check(request.error == (i == 256 ? "busy" : ""));
    }
    transport.finish();
    // The stream-backed test adapter must parse raw-pipe-sized chunks without
    // splitting or corrupting a newline-delimited request at 64 KiB boundaries.
    const std::string large_payload(65540, 'x');
    const std::string long_line = "{\"v\":0,\"id\":\"long\",\"type\":\"panic\",\"pad\":\"" + large_payload + "\"}\n";
    std::istringstream chunked_input(long_line + "{\"v\":0,\"id\":\"second\",\"type\":\"panic\"}\n" +
                                     std::string(LineLimit + 1, 'x') + "\n");
    std::ostringstream chunked_output;
    Transport chunked(chunked_input, chunked_output);
    chunked.start();
    Request first_chunk, second_chunk, excess_chunk;
    check(chunked.next(first_chunk, std::chrono::seconds(5)));
    check(first_chunk.error.empty() && first_chunk.value["id"] == "long");
    check(first_chunk.value["pad"].get<std::string>() == large_payload);
    chunked.complete(first_chunk);
    check(chunked.next(second_chunk, std::chrono::seconds(5)));
    check(second_chunk.error.empty() && second_chunk.value["id"] == "second");
    chunked.complete(second_chunk);
    check(chunked.next(excess_chunk, std::chrono::seconds(5)));
    check(excess_chunk.error == "limit");
    chunked.finish();

    // Coalescing must inspect the message before moving it into its slot.
    // MSVC evaluates JSON's by-value assignment argument before the left-hand
    // conditional expression, exposing a value() call on a moved-from null.
    std::istringstream coalesced_input("");
    std::ostringstream coalesced_output;
    Transport coalesced(coalesced_input, coalesced_output);
    coalesced.send({{"type", "status"}, {"probe", 0}}, true);
    coalesced.send({{"type", "status"}, {"probe", 1}}, true);
    coalesced.send({{"type", "telemetry"}, {"probe", 2}}, true);
    coalesced.start();
    coalesced.finish();
    std::istringstream coalesced_messages(coalesced_output.str());
    std::string message;
    check(bool(std::getline(coalesced_messages, message)));
    check(strict_json(message) == Json({{"type", "status"}, {"probe", 1}}));
    check(bool(std::getline(coalesced_messages, message)));
    check(strict_json(message) == Json({{"type", "telemetry"}, {"probe", 2}}));
    check(!std::getline(coalesced_messages, message));

    // P1-e: a held writer must retain the first controller push in its own
    // slot. Status and telemetry are independent; reliable replies still win.
    std::istringstream controller_input("");
    std::ostringstream controller_output;
    Transport controller_transport(controller_input, controller_output);
    controller_transport.send({{"type", "controller"}, {"probe", 10}}, true);
    controller_transport.send({{"type", "status"}, {"probe", 20}}, true);
    controller_transport.send({{"type", "telemetry"}, {"probe", 30}}, true);
    controller_transport.send({{"type", "controller"}, {"probe", 11}}, true);
    controller_transport.send({{"re", "reliable"}, {"ok", true}});
    controller_transport.start();
    controller_transport.finish();
    std::istringstream controller_messages(controller_output.str());
    check(bool(std::getline(controller_messages, message)));
    check(strict_json(message) == Json({{"re", "reliable"}, {"ok", true}}));
    std::map<std::string, int> controller_probes;
    while (std::getline(controller_messages, message)) {
        const auto value = strict_json(message);
        check(controller_probes.emplace(value["type"].get<std::string>(),
                                        value["probe"].get<int>()).second);
    }
    check(controller_probes == std::map<std::string, int>{
        {"controller", 10}, {"status", 20}, {"telemetry", 30}});

    ObservedMidi fake(true, false);
    auto endpoints = fake.endpoints();
    check(endpoints.size() == 1);
    int messages = 0;
    wirescape::midi::Callback cb{
        &messages, [](void *context, const uint8_t *, size_t, uint64_t) { ++*static_cast<int *>(context); }, nullptr};
    check(fake.open(endpoints[0], cb));
    check(fake.activity().empty());
    uint8_t on[] = {0x90, 60, 100}, off[] = {0x90, 60, 0};
    check(fake.inject(endpoints[0], on, 3, 100));
    check(fake.held() == Json::array({60}));
    check(fake.inject(endpoints[0], off, 3, 110));
    check(fake.held().empty());
    check(messages == 2);
    fake.inject(endpoints[0], on, 3, app_engine_clock_ns());
    check(!fake.activity().empty());
    fake.clear_notes();
    check(fake.held().empty());
    uint32_t midi2_on[] = {0x40903c00, 0}, midi2_off[] = {0x40803c00, 0};
    check(fake.inject_ump(endpoints[0], midi2_on, 2, app_engine_clock_ns()));
    check(fake.held() == Json::array({60}));
    check(fake.inject_ump(endpoints[0], midi2_off, 2, app_engine_clock_ns()));
    check(fake.held().empty());
    fake.inject(endpoints[0], on, 3, 120);
    fake.close(endpoints[0]);
    check(fake.held().empty());
    wirescape::engine2::Config config{};
    config.sample_rate = 48000;
    config.max_block = 128;
    config.max_nodes = 64;
    config.event_budget = 2048;
    wirescape::audio::EngineOwner catalogue(app_engine_create(&config), app_engine_destroy);
    std::string error;
    const char *patch =
        R"({"format":"wirescape.native.patch","version":2,"settings":{},"modules":[{"id":1,"module":"essentials.vco","version":2},{"id":7,"module":"essentials.output","version":2}],"connections":[{"kind":"signal","from":{"module":1,"port":"audio"},"to":{"module":7,"port":"audio"}}],"outputs":[{"module":7,"port":"audio","bus_channel":0},{"module":7,"port":"audio","bus_channel":1}]})";
    wirescape::audio::EngineOwner engine(wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error),
                                         app_engine_destroy);
    check(bool(engine));
    float scratch[256]{}, output_block[256]{};
    std::atomic<uint64_t> faults{0};
    check(wirescape::audio::render_callback_block(engine.get(), scratch, 128, output_block, 128, app_engine_clock_ns(),
                                                  faults));
    ws2_event parameter{};
    parameter.struct_size = sizeof(parameter);
    parameter.type = WS2_PARAM;
    const char *parameter_id = app_engine_native_descriptor(engine.get(), "essentials.vco")->params[0].id;
    const auto parameter_generation = app_engine_generation(engine.get());
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    bool okay = true;
    for (int i = 0; i < 1000; ++i) {
        parameter.value = float(220 + i % 100);
        okay = okay && app_engine_enqueue(engine.get(), 1, parameter, 0, parameter_generation, parameter_id) == WS2_OK;
        okay = okay && wirescape::audio::render_callback_block(engine.get(), scratch, 128, output_block, 128,
                                                               app_engine_clock_ns(), faults);
    }
    allocation_watch::enabled.store(false);
    check(okay);
    check(allocation_watch::count.load() == 0);
    check(faults.load() == 0);

    // D5: compare ramped samples to a lockstep non-ramped reference. The
    // reference preserves the oscillator's actual audio, not synthesized silence.
    wirescape::audio::EngineOwner reference(
        wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error), app_engine_destroy);
    wirescape::audio::EngineOwner faded(wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error),
                                        app_engine_destroy);
    check(bool(reference) && bool(faded));
    float dry[128]{}, wet[128]{};
    float *dry_rows[] = {dry}, *wet_rows[] = {wet};
    auto render = [&](AppEngine *left, AppEngine *right) {
        check(app_engine_render_channels(left, wet_rows, 1, 128) == WS2_OK);
        check(app_engine_render_channels(right, dry_rows, 1, 128) == WS2_OK);
    };
    auto render_at = [&](uint64_t callback_ns) {
        check(app_engine_render_live(faded.get(), wet_rows, 1, 128, callback_ns) == WS2_OK);
        check(app_engine_render_channels(reference.get(), dry_rows, 1, 128) == WS2_OK);
    };
    render(faded.get(), reference.get()); // both graphs initially at unity
    app_engine_begin_master_fade_out(faded.get());
    check(app_engine_master_fade_out_started_ns(faded.get()) == 0);
    float expected_gain = 1.0f;
    const float step = 1.0f / 480.0f;
    int blocks = 0, nonzero_old = 0;
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    // Normal order: the callback timestamp follows the request and wins the max().
    const uint64_t first_fade_ns = app_engine_clock_ns() + 1000000000ULL;
    check(first_fade_ns > app_engine_master_fade_out_requested_ns(faded.get()));
    while (!app_engine_master_fade_silent(faded.get()) && blocks < 8) {
        render_at(first_fade_ns + uint64_t(blocks) * 2666667ULL);
        ++blocks;
        for (int i = 0; i < 128; ++i) {
            expected_gain = std::max(0.0f, expected_gain - step);
            check(std::abs(wet[i] - dry[i] * expected_gain) < 0.0002f);
            if (std::abs(wet[i]) > 0.001f) ++nonzero_old;
        }
    }
    allocation_watch::enabled.store(false);
    check(app_engine_master_fade_silent(faded.get()) && nonzero_old > 0);
    check(app_engine_master_fade_out_started_ns(faded.get()) == first_fade_ns);
    check(blocks * 128 <= 480 + 256); // fade edge + a complete zero block
    check(allocation_watch::count.load() == 0);
    for (float sample : wet) check(sample == 0.0f);

    // Forced callback/request overlap: render entered before control's fade request.
    // Its entry timestamp is therefore older even if it applies the fade after render.
    app_engine_begin_master_fade_out(reference.get());
    const uint64_t requested_ns = app_engine_master_fade_out_requested_ns(reference.get());
    check(requested_ns > 1 && app_engine_master_fade_out_started_ns(reference.get()) == 0);
    allocation_watch::count.store(0);
    allocation_watch::enabled.store(true);
    const bool overlap_ok = app_engine_render_live(reference.get(), dry_rows, 1, 128, requested_ns - 1) == WS2_OK;
    allocation_watch::enabled.store(false);
    check(overlap_ok && allocation_watch::count.load() == 0);
    check(app_engine_master_fade_out_started_ns(reference.get()) == requested_ns);
    // The once-only render publication must not move if another faded block arrives.
    check(app_engine_render_live(reference.get(), dry_rows, 1, 128, requested_ns + 1000000) == WS2_OK);
    check(app_engine_master_fade_out_started_ns(reference.get()) == requested_ns);

    // No callback: zero timestamp, no synthetic fade-start proof, bounded watchdog.
    wirescape::audio::EngineOwner stalled(
        wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error), app_engine_destroy);
    check(bool(stalled));
    app_engine_begin_master_fade_out(stalled.get());
    check(app_engine_master_fade_out_started_ns(stalled.get()) == 0);
    check(!app_engine_master_fade_silent(stalled.get()));
    app_engine_resume_master_fade(stalled.get());

    // New graph starts hard muted and rises only during its own render blocks.
    wirescape::audio::EngineOwner next(wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error),
                                       app_engine_destroy);
    wirescape::audio::EngineOwner next_reference(
        wirescape::document::load_runtime_patch(patch, catalogue.get(), config, error), app_engine_destroy);
    check(bool(next) && bool(next_reference));
    app_engine_prepare_master_fade_in(next.get());
    expected_gain = 0.0f;
    blocks = 0;
    bool rose = false;
    while (blocks < 8) {
        render(next.get(), next_reference.get());
        ++blocks;
        for (int i = 0; i < 128; ++i) {
            expected_gain = std::min(1.0f, expected_gain + step);
            check(std::abs(wet[i] - dry[i] * expected_gain) < 0.0002f);
            if (std::abs(wet[i]) > 0.001f) rose = true;
        }
        if (expected_gain >= 1.0f) break;
    }
    check(rose && app_engine_master_fade_in_started(next.get()));
    check(blocks * 128 <= 480 + 128);
    // Null-sink deterministic clock bounds the complete mute/swap/unmute
    // envelope well below 150 ms at 48 kHz, independent of device timing.
    check((blocks + 6) * 128.0 / 48000.0 < 0.150);
    return 0;
}
int main() noexcept {
    try {
        return run_tests();
    } catch (const std::exception &error) {
        std::cerr << "sidecar unit: " << error.what() << '\n';
        return 1;
    } catch (...) {
        std::cerr << "sidecar unit: unknown exception\n";
        return 1;
    }
}

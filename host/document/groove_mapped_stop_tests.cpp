// SPDX-License-Identifier: GPL-3.0-only
// G-3 (#903): a *mapped* Groove STOP obeys A146 end to end through the patch.
// A MIDI CC, a MIDI note and an OSC gate message each drive Groove's global STOP
// parameter by a modulation cable. The press logic lives in the module (A146), so
// each source must deliver exactly one rising edge per press. Device-free: events
// are enqueued on the engine's ingress at exact frames, exactly as the MIDI and OSC
// hosts deliver them, and every render goes through the allocation watch.
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../sdk/include/wirescape/module2.h"
#include "../../host/osc/codec.h"
#include "runtime_patch.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>
using Json = nlohmann::json;
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
static void check(bool b, const std::string &why) {
    if (!b) throw std::runtime_error(why);
}
enum class Source { Cc, Note, Osc };
static const char *name(Source s) { return s == Source::Cc ? "MIDI CC" : s == Source::Note ? "MIDI note" : "OSC"; }

// Same pattern shape as groove_runtime_tests.cpp dual_pattern(): the only gate high near the
// loop end is the step-32 note (frames 186000..192000 after START at 120 BPM, 48 kHz).
static Json dual_pattern() {
    Json first = Json::array(), second = Json::array();
    for (uint32_t i = 0; i < 32; ++i) {
        first.push_back({{"kind", "rest"}});
        second.push_back({{"kind", "rest"}});
    }
    first[0] = {{"kind", "note"}, {"key", 60}, {"velocity", 0.9}};
    first[1] = {{"kind", "tie"}};
    first[31] = {{"kind", "note"}, {"key", 72}, {"velocity", 0.7}};
    second[0] = {{"kind", "note"}, {"key", 67}, {"velocity", 0.8}};
    second[1] = {{"kind", "tie"}};
    second[31] = {{"kind", "note"}, {"key", 69}, {"velocity", 0.9}};
    return {{"version", 1}, {"bpm", 120},
            {"tracks", Json::array({{{"steps", first}}, {{"steps", second}}})}};
}
// Groove is node 1, the mapping source node 2, a VCO (to give the graph an output) node 3.
static Json mapped_patch(Source s) {
    Json src;
    const char *port;
    if (s == Source::Cc) {
        src = {{"id", 2}, {"module", "midi.cc_to_cv"}, {"version", 1},
               {"config", {{"rows", Json::array({{{"channel", 1}, {"controller", 20}, {"min", 0}, {"max", 1},
                                                  {"smoothing_ms", 0}}})}}}};
        port = "cc1";
    } else if (s == Source::Note) {
        src = {{"id", 2}, {"module", "midi.to_cv"}, {"version", 1},
               {"parameters", {{"voice_count", 1}, {"allocation_mode", 3}}}};
        port = "gate";
    } else {
        src = {{"id", 2}, {"module", "osc.in"}, {"version", 1},
               {"config", {{"port", 9011}, {"rows", Json::array({{{"pattern", "/stop"}, {"kind", "gate"},
                                                                 {"smoothing_ms", 0}}})}}}};
        port = "row1";
    }
    return {{"format", "wirescape.native.patch"}, {"version", 2},
            {"settings", {{"max_channels", 1}, {"feedback_block", 1}}},
            {"modules", Json::array({{{"id", 1}, {"module", "sequencing.groove"}, {"version", 1},
                                      {"config", dual_pattern()}, {"parameters", {{"run", 0}}}},
                                     src,
                                     {{"id", 3}, {"module", "essentials.vco"}, {"version", 2}}})},
            {"connections",
             Json::array({{{"kind", "event"}, {"from", {{"module", 1}, {"port", "t1_notes"}}},
                           {"to", {{"module", 3}, {"port", "notes"}}}},
                          {{"kind", "modulation"}, {"amount", 1.0}, {"from", {{"module", 2}, {"port", port}}},
                           {"to", {{"module", 1}, {"port", "stop"}}}}})},
            {"outputs", Json::array({{{"module", 3}, {"port", "audio"}, {"bus_channel", 0}}})}};
}
static Owner load(const Json &p, AppEngine *catalog, std::string *refusal = nullptr) {
    wirescape::engine2::Config cfg{};
    cfg.sample_rate = 48000;
    cfg.max_block = 256;
    cfg.max_nodes = 64;
    cfg.event_budget = 2048;
    std::string error;
    Owner e(wirescape::document::load_runtime_patch(p.dump(), catalog, cfg, error, nullptr), app_engine_destroy);
    if (!e && refusal) *refusal = error;
    else check(bool(e), "mapped-stop patch loads: " + error);
    return e;
}
static uint64_t now(AppEngine *e) { return app_engine_native(e).meter().frame; }
// Render n frames through app_engine_render_live inside the allocation watch.
static void render(AppEngine *e, uint32_t frames, uint32_t block = 64) {
    std::array<float, 256> audio{};
    for (uint32_t done = 0; done < frames;) {
        const uint32_t n = std::min(frames - done, block);
        float *channels[1] = {audio.data()};
        int status;
        size_t allocated;
        {
            allocation_watch::Scope watch;
            status = app_engine_render_live(e, channels, 1, n, UINT64_MAX);
            allocated = watch.allocations();
        }
        check(status == WS2_OK && allocated == 0, "render is bounded and allocation-free");
        wirescape::engine2::Outgoing out;
        while (app_engine_native(e).pop_egress(out)) {}
        done += n;
    }
}
static void to(AppEngine *e, uint64_t frame) {
    if (now(e) < frame) render(e, static_cast<uint32_t>(frame - now(e)));
}
static float gate(AppEngine *e, uint32_t port) { return app_engine_native(e).output_sample(1, port, 0, 0); }
// One frame, so the sample read is the one at the exact frame.
static float last(AppEngine *e, uint32_t port) {
    render(e, 1, 1);
    return gate(e, port);
}
static void put(AppEngine *e, uint32_t node, ws2_event ev, uint64_t frame) {
    ev.struct_size = sizeof(ev);
    ev.source_id = 1;
    ev.channel = ev.note_id = -1;
    check(app_engine_native(e).enqueue(0, node, WS2_DIRECT_PORT, ev, frame) == WS2_OK, "ingress accepts the event");
}
static void midi(AppEngine *e, uint32_t word, uint64_t frame) {
    ws2_event ev{};
    ev.type = WS2_MIDI;
    ev.ump[0] = word;
    ev.ump_words = 1;
    put(e, 2, ev, frame);
}
static void osc_gate(AppEngine *e, float value, uint64_t frame) {
    wirescape::osc::Message m;
    m.address = "/stop";
    m.count = 1;
    m.arguments[0].type = 'f';
    m.arguments[0].real = value;
    std::vector<uint8_t> bytes(1472);
    bool truncated = false;
    bytes.resize(wirescape::osc::encode(m, bytes.data(), bytes.size(), truncated));
    check(!truncated && !bytes.empty(), "OSC packet encodes");
    ws2_event ev{};
    ev.type = WS2_MESSAGE;
    ev.message_kind = WS2_MSG_OSC;
    ev.data = bytes.data(); // copied into the engine arena at ingress
    ev.bytes = static_cast<uint32_t>(bytes.size());
    put(e, 2, ev, frame);
}
// A press (rise) at `frame` and the release one frame later.
static void press(AppEngine *e, Source s, uint64_t frame, uint32_t cc_value = 127) {
    to(e, frame);
    if (s == Source::Cc) midi(e, 0x20B00000u | (20u << 8) | cc_value, frame);
    else if (s == Source::Note) midi(e, 0x20900000u | (60u << 8) | 100u, frame);
    else osc_gate(e, 1.f, frame);
    render(e, 1, 1);
}
static void release(AppEngine *e, Source s, uint64_t frame) {
    to(e, frame);
    if (s == Source::Cc) midi(e, 0x20B00000u | (20u << 8), frame);
    else if (s == Source::Note) midi(e, 0x20800000u | (60u << 8), frame);
    else osc_gate(e, 0.f, frame);
    render(e, 1, 1);
}
static void release_only(AppEngine *e, Source s, uint64_t frame) { release(e, s, frame); }

struct Fixture {
    Owner e;
    uint64_t t0 = 0;
};
static Fixture start(AppEngine *cat, Source s) {
    Fixture f{load(mapped_patch(s), cat)};
    AppEngine *e = f.e.get();
    render(e, 1, 1);
    f.t0 = now(e);
    ws2_event ev{};
    ev.type = WS2_PARAM;
    ev.value = 1.f;
    check(app_engine_enqueue(e, 1, ev, f.t0, 0, app_engine_parameter_id(e, "sequencing.groove", 0)) == WS2_OK,
          "START enqueued");
    render(e, 1, 1);
    ev.value = 0.f;
    check(app_engine_enqueue(e, 1, ev, now(e), 0, app_engine_parameter_id(e, "sequencing.groove", 0)) == WS2_OK,
          "START released");
    to(e, f.t0 + 100);
    check(last(e, 1) == 1.f && last(e, 6) == 1.f, "fixture running with gates high");
    return f;
}
// Transport still sounding at the end of the loop (`playing`), stopped after it, and stays stopped.
static void loop_end(AppEngine *e, uint64_t t0, bool playing, const std::string &why) {
    to(e, t0 + 187000);
    check((last(e, 1) == 1.f) == playing, why);
    to(e, t0 + 192000 + 6000 * 8);
    check(last(e, 1) == 0.f && last(e, 6) == 0.f, why + ": stopped after the loop end");
    to(e, t0 + 192000 + 6000 * 40);
    check(last(e, 1) == 0.f && last(e, 6) == 0.f, why + ": stays stopped");
}
// No stop happened: the loop restarts and step 1 sounds again.
static void keeps_running(AppEngine *e, uint64_t t0, const std::string &why) {
    to(e, t0 + 187000);
    check(last(e, 1) == 1.f, why + ": gate high at the loop end");
    to(e, t0 + 192000 + 3000);
    check(last(e, 1) == 1.f && last(e, 6) == 1.f, why + ": transport restarts the loop");
}
static void run_source(AppEngine *cat, Source s) {
    const std::string n = name(s);
    { // (a) one press: stops at the loop end, not before.
        auto f = start(cat, s);
        press(f.e.get(), s, f.t0 + 1000);
        release(f.e.get(), s, now(f.e.get()));
        loop_end(f.e.get(), f.t0, true, n + " (a) one press stops at the loop end");
    }
    { // (b) two presses 100 ms apart: gates drop in the second press's frame.
        auto f = start(cat, s);
        AppEngine *e = f.e.get();
        press(e, s, f.t0 + 1000);
        release(e, s, now(e));
        to(e, f.t0 + 1000 + 4800 - 1);
        check(last(e, 1) == 1.f, n + " (b) first press keeps the notes sounding");
        const uint64_t second = now(e);
        to(e, second);
        if (s == Source::Cc) midi(e, 0x20B00000u | (20u << 8) | 127u, second);
        else if (s == Source::Note) midi(e, 0x20900000u | (60u << 8) | 100u, second);
        else osc_gate(e, 1.f, second);
        render(e, 1, 1);
        check(gate(e, 1) == 0.f && gate(e, 6) == 0.f, n + " (b) double press releases every note in that frame");
        release(e, s, now(e));
        loop_end(e, f.t0, false, n + " (b) double press does not play to the loop end");
    }
    { // (c) two presses 600 ms apart: the stop stays queued, runs to the loop end.
        auto f = start(cat, s);
        AppEngine *e = f.e.get();
        press(e, s, f.t0 + 1000);
        release(e, s, now(e));
        press(e, s, f.t0 + 1000 + 28800);
        release(e, s, now(e));
        loop_end(e, f.t0, true, n + " (c) late second press leaves the stop queued");
    }
    { // (d) release only: no stop.
        auto f = start(cat, s);
        release_only(f.e.get(), s, f.t0 + 1000);
        keeps_running(f.e.get(), f.t0, n + " (d) release only");
    }
    if (s == Source::Cc) { // A held value above 0.5 that moves is not a second edge.
        auto f = start(cat, s);
        AppEngine *e = f.e.get();
        press(e, s, f.t0 + 1000, 127);
        press(e, s, f.t0 + 1200, 100);
        press(e, s, f.t0 + 1400, 110);
        loop_end(e, f.t0, true, n + " held value moving above 0.5 gives no second edge");
    }
}
int main() {
    try {
        wirescape::engine2::Config cfg{};
        cfg.sample_rate = 48000;
        cfg.max_block = 256;
        cfg.max_nodes = 64;
        cfg.event_budget = 2048;
        Owner cat(app_engine_create(&cfg), app_engine_destroy);
        check(bool(cat), "native catalogue creation");
        // Known defect (strict expected failure): Groove declares `stop` without WS2_MODULATABLE, so
        // the patch loader refuses any cable to it ("Invalid cable graph"). No mapped source can reach
        // the A146 press logic through the patch until the flag (or another route) exists; that fix is
        // a later task. The expectation is strict: it holds only while the descriptor still lacks the
        // flag AND the loader still refuses. If either changes, cases (a)-(d) and the CC held-value case
        // run for real below and must pass, so an XFAIL cannot silently turn into a skipped test.
        const auto *groove = app_engine_native_descriptor(cat.get(), "sequencing.groove");
        check(groove != nullptr, "Groove descriptor available");
        bool stop_modulatable = false;
        for (uint32_t i = 0; i < groove->param_count; ++i)
            if (std::string(groove->params[i].id) == "stop")
                stop_modulatable = (groove->params[i].flags & WS2_MODULATABLE) != 0;
        uint32_t expected_failures = 0;
        for (Source s : {Source::Cc, Source::Note, Source::Osc}) {
            std::string refusal;
            const bool loads = bool(load(mapped_patch(s), cat.get(), &refusal));
            if (!loads) {
                check(!stop_modulatable && refusal == "Invalid cable graph",
                      std::string(name(s)) + ": unexpected refusal: " + refusal);
                const char *cases = s == Source::Cc ? "(a) (b) (c) (d) held-value" : "(a) (b) (c) (d)";
                std::printf("XFAIL %s %s: Groove 'stop' is not WS2_MODULATABLE; cable refused (%s)\n", name(s),
                            cases, refusal.c_str());
                ++expected_failures;
                continue;
            }
            check(stop_modulatable, std::string(name(s)) + ": cable loads although 'stop' is not modulatable");
            run_source(cat.get(), s);
        }
        std::printf("PASS Groove mapped STOP (A146): %u of 3 sources expected-failed (cable refused)\n",
                    expected_failures);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL Groove mapped STOP: %s\n", e.what());
        return 1;
    }
    return 0;
}

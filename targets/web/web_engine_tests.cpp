// SPDX-License-Identifier: GPL-3.0-only
// Native tests for the browser demo engine's C surface (device-free).
#include "web_engine.h"
#include "app_engine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iterator>
#include <memory>
#include <set>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

using Json = nlohmann::json;
static int failures = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x);                                                    \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

static Json command(const Json &c) { return Json::parse(wsw_command(c.dump().c_str())); }
static Json load(const std::string &path) {
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return Json::parse(s.str());
}
static float loudest(int blocks) {
    float peak = 0;
    for (int i = 0; i < blocks; ++i) {
        auto *left = wsw_render(128);
        auto *right = wsw_right();
        for (int j = 0; j < 128; ++j) {
            if (!std::isfinite(left[j]) || !std::isfinite(right[j])) return -1;
            peak = std::fmax(peak, std::fmax(std::fabs(left[j]), std::fabs(right[j])));
        }
    }
    return peak;
}

// Each CTest uses a fresh process: wsw_init deliberately keeps one engine per process.
static int macro_rate(double rate) {
    CHECK(wsw_init(rate) == 1);
    Json patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2,
        "settings": {"sample_rate": 48000},
        "modules": [{"id": 1, "module": "essentials.output"}],
        "connections": []})json");
    CHECK(command({{"type", "loadGraph"}, {"patch", patch}})["ok"] == true);
    patch["modules"].push_back({{"id", 2}, {"module", "ports.macro_oscillator"}});
    const auto reply = command({{"type", "loadGraph"}, {"patch", patch}});
    std::printf("macro rate=%.0f saved_rate=48000 reply=%s\n", rate, reply.dump().c_str());
    if (rate == 48000) CHECK(reply["ok"] == true);
    if (reply["ok"] == true) {
        CHECK(reply["gen"] == "2");
    } else {
        CHECK(reply["code"] == "refused");
        CHECK(reply["gen"] == "1"); // Failed prepare cannot replace the existing graph.
        const auto message = reply.value("message", "");
        CHECK(message.find(std::to_string(static_cast<uint32_t>(rate))) != std::string::npos);
        CHECK(message.find("ports.macro_oscillator requires 48000 Hz") != std::string::npos);
        CHECK(message.find("prepare") != std::string::npos);
        CHECK(message.size() <= 320);
        CHECK(loudest(4) == 0);
    }
    return failures ? 1 : 0;
}

static float activity(const Json &t, const char *key) {
    return t.contains("eventActivity") ? t["eventActivity"].value(key, 0.f) : 0.f;
}
static uint32_t pack(uint32_t status, uint32_t d1 = 0, uint32_t d2 = 0) { return status | d1 << 8 | d2 << 16; }

// Web MIDI ingress (wsw_midi): the same routes as the sidecar's MIDI host. midi.in takes raw
// UMP from its configured endpoint or every enabled input; host.keyboard takes note on/off.
static int midi_ingress(const std::string &examples) {
    CHECK(wsw_init(48000) == 1);
    const uint32_t on = pack(0x90, 60, 100), off = pack(0x80, 60, 0);
    // No graph and no listed source: nothing is delivered.
    CHECK(wsw_midi(1, on, 3) == 0);
    auto sources = [](const Json &list) { return command({{"type", "web.midiSources"}, {"sources", list}}); };
    CHECK(sources(Json::array({{{"source", 1}, {"name", "Keys"}, {"system_name", "k1"}}}))["ok"] == true);
    CHECK(sources(Json::array({{{"source", 0}, {"name", "Zero"}}}))["ok"] == false);
    CHECK(sources(Json::array({{{"source", 1}, {"name", "A"}}, {{"source", 1}, {"name", "B"}}}))["code"] == "duplicate");
    CHECK(wsw_midi(1, on, 3) == 0); // listed, but no graph yet

    // The MIDI class demo (midi.in -> midi.to_cv -> Macro -> VCF -> VCA) now loads and plays.
    auto demo = load(examples + "/class_demo_3_macro.json");
    auto reply = command({{"type", "loadGraph"}, {"patch", demo}});
    if (reply["ok"] != true) std::printf("midi demo refused: %s\n", reply.dump().c_str());
    CHECK(reply["ok"] == true);
    const float before = loudest(100);
    CHECK(wsw_midi(1, on, 3) == 1);
    loudest(1);
    CHECK(activity(Json::parse(wsw_telemetry()), "1:midi") == 1.f);
    const float after = loudest(400);
    std::printf("midi demo peak before=%.6f after note on=%.6f\n", before, after);
    CHECK(after > 0.0001f && after < 8.f);
    CHECK(wsw_midi(1, off, 3) == 1);
    CHECK(wsw_midi(1, pack(0xb0, 74, 64), 3) == 1); // CC
    CHECK(wsw_midi(1, pack(0xc0, 5), 2) == 1);      // program change
    CHECK(wsw_midi(1, pack(0xf8), 1) == 1);         // clock
    // Malformed or unsupported bytes are dropped, as host/midi Service::midi1 drops them.
    CHECK(wsw_midi(1, pack(0xf0, 1, 2), 3) == 0); // SysEx
    CHECK(wsw_midi(1, pack(0x90, 60), 2) == 0);   // short note on
    CHECK(wsw_midi(1, pack(0x3c, 100), 2) == 0);  // running status
    CHECK(wsw_midi(1, pack(0x90, 200, 1), 3) == 0);
    CHECK(wsw_midi(2, on, 3) == 0); // unknown source
    CHECK(wsw_midi(1, 0, 0) == 1);  // release this input's notes

    // A midi.in bound to another endpoint ignores this input; its own input reaches it.
    Json bound = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2,
        "modules": [
            {"id": 1, "module": "midi.in", "config": {"endpoint": "Pads", "system_name": "p1"}},
            {"id": 2, "module": "midi.to_cv"},
            {"id": 7, "module": "essentials.output"}],
        "connections": [{"kind": "event", "from": {"module": 1, "port": "midi"}, "to": {"module": 2, "port": "midi"}}]})json");
    CHECK(command({{"type", "loadGraph"}, {"patch", bound}})["ok"] == true);
    CHECK(wsw_midi(1, on, 3) == 0);
    CHECK(sources(Json::array({{{"source", 1}, {"name", "Keys"}, {"system_name", "k1"}},
                               {{"source", 2}, {"name", "Pads"}, {"system_name", "p1"}}}))["ok"] == true);
    CHECK(wsw_midi(2, on, 3) == 1);
    loudest(1);
    CHECK(activity(Json::parse(wsw_telemetry()), "1:midi") == 1.f);
    CHECK(wsw_midi(1, on, 3) == 0);

    // host.keyboard plays from every enabled input (notes only, like the sidecar's keyboard route).
    CHECK(command({{"type", "loadGraph"}, {"patch", load(examples + "/chaos_two.json")}})["ok"] == true);
    CHECK(wsw_midi(1, pack(0xb0, 1, 64), 3) == 0); // CC: no keyboard meaning
    CHECK(wsw_midi(1, pack(0x91, 64, 90), 3) == 1);
    loudest(1);
    CHECK(activity(Json::parse(wsw_telemetry()), "1:notes") == 1.f);
    CHECK(loudest(400) > 0.0001f);
    CHECK(wsw_midi(1, pack(0x91, 64, 0), 3) == 1); // zero-velocity note on = note off
    // A source that leaves the list is released and then ignored.
    CHECK(sources(Json::array({{{"source", 2}, {"name", "Pads"}, {"system_name", "p1"}}}))["ok"] == true);
    CHECK(wsw_midi(1, on, 3) == 0);
    CHECK(wsw_midi(2, on, 3) == 1);
    CHECK(sources(Json::array())["ok"] == true);
    CHECK(wsw_midi(2, on, 3) == 0);
    CHECK(loudest(10) >= 0);
    std::printf(failures ? "web midi: %d failure(s)\n" : "web midi: ok\n", failures);
    return failures ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--macro-44100") return macro_rate(44100);
    if (argc > 1 && std::string(argv[1]) == "--macro-48000") return macro_rate(48000);
    if (argc > 2 && std::string(argv[1]) == "--midi") return midi_ingress(argv[2]);
    const std::string examples = argc > 1 ? argv[1] : "host/examples";
    CHECK(wsw_command("{}") != nullptr);
    CHECK(wsw_init(1) == 0);
    CHECK(wsw_init(48000) == 1);
    auto catalogue = Json::parse(wsw_catalogue());
    bool has_vco = false, has_midi = false, has_osc = false;
    for (auto &m : catalogue["modules"]) {
        auto id = m["id"].get<std::string>();
        has_vco |= id == "essentials.vco";
        has_midi |= id.rfind("midi.", 0) == 0;
        has_osc |= id.rfind("osc.", 0) == 0;
    }
    CHECK(has_vco);
    CHECK(has_midi); // Web MIDI feeds midi.* (wsw_midi)
    CHECK(!has_osc);
    {
        // The web catalogue is the engine catalogue minus osc.*: no second list,
        // so a discovered module reaches the browser by itself.
        wirescape::engine2::Config config{};
        config.sample_rate = 48000;
        config.max_block = 128;
        config.max_nodes = 64;
        config.event_budget = 2048;
        std::unique_ptr<AppEngine, void (*)(AppEngine *)> engine{app_engine_create(&config), app_engine_destroy};
        CHECK(engine != nullptr);
        std::set<std::string> expected, actual;
        for (uint32_t i = 0; engine && i < app_engine_module_count(engine.get()); ++i) {
            const std::string id = app_engine_module(engine.get(), i)->id;
            if (id.rfind("osc.", 0) != 0) expected.insert(id);
        }
        for (auto &m : catalogue["modules"]) actual.insert(m["id"].get<std::string>());
        CHECK(!expected.empty());
        CHECK(actual == expected);
    }

    // No graph yet: silence, and edits are refused.
    CHECK(loudest(4) == 0);
    CHECK(command({{"type", "setParam"}, {"moduleId", 1}, {"paramId", "x"}, {"value", 0}})["code"] == "unavailable");

    // OB-a3 pin 7: the real browser-engine loadGraph refuses a disk-backed
    // native v1 document without rewriting its source or creating a backup.
    // Keep the valid v2 load below as the independent positive control.
    {
        namespace fs = std::filesystem;
        const fs::path old = fs::path(examples) / "Six_Essentials_Demo.json";
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        const fs::path staging = fs::temp_directory_path() /
                                 ("wirescape-ob-a3-web-" + std::to_string(nonce));
        CHECK(fs::create_directory(staging));
        const fs::path copied = staging / "native-v1.json";
        fs::copy_file(old, copied);
        std::ifstream input(copied, std::ios::binary);
        const std::string raw((std::istreambuf_iterator<char>(input)), {});
        CHECK(Json::parse(raw)["version"] == 1);
        const auto stamp = fs::last_write_time(copied);
        auto refusal = command({{"type", "loadGraph"}, {"patch", Json::parse(raw)}});
        CHECK(refusal["ok"] == false);
        CHECK(refusal.contains("code"));
        CHECK(loudest(2) == 0); // No graph was accepted by the refusal.
        std::ifstream recheck(copied, std::ios::binary);
        const std::string after((std::istreambuf_iterator<char>(recheck)), {});
        CHECK(after == raw && fs::last_write_time(copied) == stamp);
        CHECK(std::distance(fs::directory_iterator(staging), fs::directory_iterator{}) == 1);
        CHECK(!fs::exists(copied.string() + ".bak-v1"));
        CHECK(!fs::exists(copied.string() + ".v1.json"));
        fs::remove_all(staging);
    }

    auto patch = load(examples + "/chaos_two.json");
    auto reply = command({{"type", "loadGraph"}, {"patch", patch}});
    CHECK(reply["ok"] == true);
    CHECK(reply["gen"] == "1");
    command({{"type", "noteOn"}, {"note", 60}, {"velocity", 0.8}});
    auto t = Json::parse(wsw_telemetry());
    CHECK(t["heldNotes"] == Json::array({60}));
    float peak = loudest(400);
    CHECK(peak > 0.0001f);
    CHECK(peak < 8.f);
    {
        auto live = Json::parse(wsw_telemetry());
        CHECK(live["outputs"].is_object() && !live["outputs"].empty());
        for (auto &[key, value] : live["outputs"].items()) {
            CHECK(key.find(':') != std::string::npos);
            CHECK(value.get<double>() >= -1 && value.get<double>() <= 1);
        }
        CHECK(live["scope"].size() == 1);
        for (auto &[key, points] : live["scope"].items()) CHECK(points.size() == 64);
    }
    command({{"type", "noteOff"}, {"note", 60}});
    CHECK(Json::parse(wsw_telemetry())["heldNotes"].empty());

    // An OSC patch is refused and the live graph and generation are untouched.
    auto osc_patch = patch;
    osc_patch["modules"].push_back({{"id", 99}, {"module", "osc.in"}});
    reply = command({{"type", "loadGraph"}, {"patch", osc_patch}});
    CHECK(reply["ok"] == false);
    CHECK(reply["code"] == "unknown-module");
    CHECK(reply["gen"] == "1");

    // Out-of-range parameter is refused.
    uint32_t output = 0, chaos = 0;
    for (auto &m : patch["modules"]) {
        if (m["module"] == "essentials.output") output = m["id"];
        if (m["module"] == "essentials.chaos_lite" && !chaos) chaos = m["id"];
    }
    CHECK(command({{"type", "setParam"}, {"moduleId", chaos}, {"paramId", "nope"}, {"value", 0}})["code"] ==
          "not-found");

    // Topology edits: add a VCO, cable it to the output, then remove it.
    reply = command({{"type", "addModule"}, {"moduleId", 900}, {"moduleType", "essentials.vco"}});
    CHECK(reply["ok"] == true);
    CHECK(reply["gen"] == "2");
    Json cable = {{"from", {{"module", 900}, {"port", "saw"}}},
                  {"to", {{"module", output}, {"port", "left"}}},
                  {"kind", "signal"}};
    reply = command({{"type", "connect"}, {"connection", cable}});
    if (reply["ok"] != true) std::printf("connect: %s\n", reply.dump().c_str());
    reply = command({{"type", "connect"}, {"connection", cable}});
    CHECK(reply["ok"] == false);
    CHECK(loudest(20) >= 0);
    reply = command({{"type", "removeModule"}, {"moduleId", 900}});
    CHECK(reply["ok"] == true);
    CHECK(command({{"type", "removeModule"}, {"moduleId", 900}})["code"] == "not-found");
    // The browser has no UDP ingress: refuse OSC as well, without touching the live graph.
    auto osc_refusal = command({{"type", "addModule"}, {"moduleId", 902}, {"moduleType", "osc.in"}});
    CHECK(osc_refusal["ok"] == false);
    CHECK(osc_refusal["code"] == "unknown-module");
    CHECK(command({{"type", "selectAudioDevice"}})["code"] == "invalid");
    CHECK(Json::parse(wsw_command("not json"))["code"] == "invalid");
    CHECK(wsw_render(4096) == nullptr);
    CHECK(loudest(10) >= 0);

    // OSC-3: same optional effective_pitch map as native sidecar; stale
    // generation and no completed render never expose an old oscillator pitch.
    Json pitch_patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2,
        "modules": [
            {"id": 7, "module": "essentials.output"},
            {"id": 9, "module": "essentials.vco", "parameters": {"frequency": 440}},
            {"id": 8, "module": "ports.macro_oscillator", "parameters": {"coarse": 9}}
        ], "connections": []})json");
    CHECK(command({{"type", "loadGraph"}, {"patch", pitch_patch}})["ok"] == true);
    CHECK(Json::parse(wsw_telemetry())["effective_pitch"].empty());
    loudest(1);
    auto pitches = Json::parse(wsw_telemetry())["effective_pitch"];
    CHECK(std::fabs(pitches["9"].get<double>() - 69.) < .02);
    CHECK(std::fabs(pitches["8"].get<double>() - 69.) < .02);
    CHECK(Json::parse(wsw_telemetry())["effective_pitch"].empty()); // repeated read
    CHECK(command({{"type", "loadGraph"}, {"patch", load(examples + "/chaos_two.json")}})["ok"] == true);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["effective_pitch"].empty());

    // Groove observations are uncabled last-frame outputs from the same sampler
    // used by the sidecar. A commit and a repeated read both clear the maps.
    Json groove_patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2, "settings": {},
        "modules": [
            {"id": 1, "module": "sequencing.groove",
             "config": {"version": 1, "bpm": 300,
                        "tracks": [{"steps": [{"kind": "note", "key": 60, "velocity": 1}]}]}},
            {"id": 7, "module": "essentials.output"}],
        "connections": []})json");
    CHECK(command({{"type", "loadGraph"}, {"patch", groove_patch}})["ok"] == true);
    auto no_frame = Json::parse(wsw_telemetry());
    CHECK(no_frame["playhead"].empty() && no_frame["groove"].empty());
    loudest(1);
    auto stopped = Json::parse(wsw_telemetry());
    CHECK(stopped["playhead"]["1"] == Json::array({-1, -1}));
    CHECK(stopped["groove"]["1"][0]["playing"] == false);
    CHECK(stopped["groove"]["1"][0]["loop"] == 1);
    CHECK(command({{"type", "setParam"}, {"moduleId", 1}, {"paramId", "run"}, {"value", 1}})["ok"] == true);
    loudest(1);
    auto running = Json::parse(wsw_telemetry());
    CHECK(running["playhead"]["1"][0] == 0);
    CHECK(running["groove"]["1"][0] == Json({{"step", 0}, {"loop", 1}, {"playing", true}, {"fired", true}}));
    auto repeated = Json::parse(wsw_telemetry());
    CHECK(repeated["playhead"].empty() && repeated["groove"].empty());
    // A queued STOP ACK is not a stopped observation.
    CHECK(command({{"type", "setParam"}, {"moduleId", 1}, {"paramId", "stop"}, {"value", 1}})["ok"] == true);
    loudest(1);
    auto pending_stop = Json::parse(wsw_telemetry());
    CHECK(pending_stop["groove"]["1"][0]["playing"] == true);
    loudest(650); // v1 32-step master cycle at 300 BPM = 76800 samples
    auto complete_stop = Json::parse(wsw_telemetry());
    CHECK(complete_stop["playhead"]["1"] == Json::array({-1, -1}));
    CHECK(command({{"type", "loadGraph"}, {"patch", groove_patch}})["ok"] == true);
    auto committed = Json::parse(wsw_telemetry());
    CHECK(committed["playhead"].empty() && committed["groove"].empty());

    // A3 telemetry is read from engine2's last rendered block, not UI guesses.
    Json telemetry_patch = Json::parse(R"json({
        "format": "wirescape.native.patch",
        "version": 2,
        "settings": {},
        "modules": [
            {"id": 7, "module": "essentials.output"},
            {"id": 9, "module": "essentials.vco", "parameters": {"frequency": 440}},
            {"id": 10, "module": "essentials.lfo"},
            {"id": 12, "module": "host.keyboard"},
            {"id": 14, "module": "essentials.adsr"}
        ],
        "connections": [
            {"kind": "signal", "from": {"module": 9, "port": "audio"},
             "to": {"module": 7, "port": "audio"}},
            {"kind": "modulation", "from": {"module": 10, "port": "control"},
             "to": {"module": 9, "port": "frequency"}, "amount": 0.25},
            {"kind": "signal", "from": {"module": 12, "port": "gate"},
             "to": {"module": 14, "port": "gate"}},
            {"kind": "signal", "from": {"module": 14, "port": "envelope"},
             "to": {"module": 9, "port": "fm"}}
        ]
    })json");
    auto telemetry_reply = command({{"type", "loadGraph"}, {"patch", telemetry_patch}});
    CHECK(telemetry_reply["ok"] == true);
    if (telemetry_reply["ok"] != true) {
        std::printf("telemetry graph refused: %s\n", telemetry_reply.dump().c_str());
        return 1;
    }
    // No render after commit means no source frames: empty maps, not stale data.
    auto empty_telemetry = Json::parse(wsw_telemetry());
    for (auto key : {"effective", "phase", "envelope", "eventActivity"})
        CHECK(empty_telemetry[key].is_object() && empty_telemetry[key].empty());
    bool modulation_observed = false;
    bool phase_advanced = false;
    double last_phase = -1;
    for (int i = 0; i < 40; ++i) {
        loudest(1);
        auto frame = Json::parse(wsw_telemetry());
        CHECK(frame["effective"].contains("9"));
        CHECK(frame["effective"]["9"].contains("frequency"));
        const auto frequency = frame["effective"]["9"].value("frequency", Json{});
        if (!frequency.is_number()) {
            std::printf("missing rendered param tap: %s\n", frame.dump().c_str());
            std::fflush(stdout);
            CHECK(false);
            continue;
        }
        // B-wire: the Web host reads actual channel-0 phase from the LFO output tap.
        const auto phase = frame["phase"].value("10", Json{});
        CHECK(phase.is_number());
        if (phase.is_number()) {
            const double measured = phase.get<double>();
            CHECK(std::isfinite(measured) && measured >= 0 && measured < 1);
            if (last_phase >= 0 && std::abs(measured - last_phase) > 0.0001) phase_advanced = true;
            last_phase = measured;
        }
        CHECK(frame["eventActivity"].empty());
        CHECK(frame["outputs"].is_object() && frame["scope"].is_object());
        if (std::fabs(frequency.get<float>() - 440.f) > 0.01f) modulation_observed = true;
    }
    CHECK(modulation_observed);
    CHECK(phase_advanced); // Must advance between genuine rendered blocks, not a locally invented clock.
    // A burst emits one pulse; a new block without emitted events decays it.
    CHECK(command({{"type", "noteOn"}, {"note", 60}, {"velocity", 0.9}})["ok"] == true);
    loudest(1);
    auto first_burst = Json::parse(wsw_telemetry());
    CHECK(first_burst["eventActivity"].value("12:notes", 0.f) == 1.f);
    CHECK(first_burst["envelope"].value("14", 0.f) > 0.f);
    loudest(1);
    auto decay = Json::parse(wsw_telemetry());
    CHECK(decay["eventActivity"].value("12:notes", 0.f) > 0.f);
    CHECK(decay["eventActivity"].value("12:notes", 0.f) < 1.f);
    // Repeated reads of the same frame publish complete but empty live maps.
    auto stale = Json::parse(wsw_telemetry());
    for (auto key : {"effective", "phase", "envelope", "eventActivity"})
        CHECK(stale[key].is_object() && stale[key].empty());
    // First event after a topology edit may equal the pre-edit cumulative count:
    // commit must reset both the last-seen cursor AND the previous pulse.
    CHECK(command({{"type", "addModule"}, {"moduleId", 13}, {"moduleType", "essentials.vco"}})["ok"] == true);
    CHECK(command({{"type", "noteOn"}, {"note", 61}, {"velocity", 0.9}})["ok"] == true);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["eventActivity"].value("12:notes", 0.f) == 1.f);
    CHECK(command({{"type", "loadGraph"}, {"patch", telemetry_patch}})["ok"] == true);
    CHECK(command({{"type", "noteOn"}, {"note", 62}, {"velocity", 0.9}})["ok"] == true);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["eventActivity"].value("12:notes", 0.f) == 1.f);
    const auto modulation = telemetry_patch["connections"][1];
    CHECK(command({{"type", "disconnect"}, {"connection", modulation}})["ok"] == true);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["effective"].empty());
    // Replacing the graph with no LFO must clear its measured phase immediately.
    Json without_lfo = telemetry_patch;
    without_lfo["modules"] = Json::array();
    without_lfo["modules"].push_back({{"id", 7}, {"module", "essentials.output"}});
    without_lfo["connections"] = Json::array();
    CHECK(command({{"type", "loadGraph"}, {"patch", without_lfo}})["ok"] == true);
    CHECK(Json::parse(wsw_telemetry())["phase"].empty());
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["phase"].empty());
    // Report JSON snapshot cost in native Web job output. This is diagnostic,
    // not a new performance threshold, and never runs in the realtime engine.
    std::chrono::microseconds telemetry_cost{0};
    for (int i = 0; i < 100; ++i) {
        loudest(1);
        auto start = std::chrono::steady_clock::now();
        (void)wsw_telemetry();
        const auto elapsed = std::chrono::steady_clock::now() - start;
        telemetry_cost += std::chrono::duration_cast<std::chrono::microseconds>(elapsed);
    }
    std::printf("wsw_telemetry 100 frames: %lld us total; %.2f us/sample (native Web CI)\n",
                static_cast<long long>(telemetry_cost.count()), telemetry_cost.count() / 100.);
    // CTest hides successful stdout: publish the same measured diagnostic to
    // the existing Actions step summary, without changing protected CI jobs.
    if (const char *summary = std::getenv("GITHUB_STEP_SUMMARY")) {
        std::ofstream report(summary, std::ios::app);
        report << "Native `wsw_telemetry` JSON: ";
        report << telemetry_cost.count() << " us / 100 frames; ";
        report << telemetry_cost.count() / 100. << " us/sample (diagnostic; not a threshold).\n";
    }

    std::printf(failures ? "web_engine_tests: %d failure(s)\n" : "web_engine_tests: ok\n", failures);
    return failures ? 1 : 0;
}

// SPDX-License-Identifier: GPL-3.0-only
// Native tests for the browser demo engine's C surface (device-free).
#include "web_engine.h"
#include "app_engine.h"
#include "groove_data_migration.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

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

// ---- Live structural edits (inline replan) -------------------------------------------------
// Each run starts a fresh engine (wsw_shutdown), so an edited run can be compared sample for
// sample with an unedited run of the same patch.
struct Run {
    std::vector<float> samples; // left then right, per 128-frame block
    std::vector<Json> telemetry;
};
static void record(Run &run, int blocks) {
    for (int i = 0; i < blocks; ++i) {
        const float *left = wsw_render(128);
        const float *right = wsw_right();
        run.samples.insert(run.samples.end(), left, left + 128);
        run.samples.insert(run.samples.end(), right, right + 128);
    }
}
static Json observe(Run &run) {
    run.telemetry.push_back(Json::parse(wsw_telemetry()));
    return run.telemetry.back();
}
static void fresh_engine() {
    wsw_shutdown();
    CHECK(wsw_init(48000) == 1);
}
static uint64_t setup_bytes() { return app_engine_get_meter(wsw_live_engine()).setup_bytes; }
static Json signal(uint32_t from, const char *out, uint32_t to, const char *in) {
    return {{"kind", "signal"}, {"from", {{"module", from}, {"port", out}}}, {"to", {{"module", to}, {"port", in}}}};
}
static bool ok(const Json &reply, const char *what) {
    if (reply["ok"] != true) std::printf("%s refused: %s\n", what, reply.dump().c_str());
    return reply["ok"] == true;
}

// VCO -> VCF (LFO on cutoff) -> Delay -> Output, plus a Keyboard -> ADSR -> VCA voice on the right.
static Json live_patch() {
    return Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2, "settings": {},
        "modules": [
            {"id": 7, "module": "essentials.output"},
            {"id": 9, "module": "essentials.vco", "parameters": {"frequency": 110}},
            {"id": 10, "module": "essentials.lfo", "parameters": {"rate": 3}},
            {"id": 11, "module": "essentials.vcf", "parameters": {"cutoff": 800, "resonance": 0.5}},
            {"id": 12, "module": "fx.delay", "parameters": {"time": 0.05, "feedback": 0.6, "mix": 0.5}},
            {"id": 13, "module": "host.keyboard"},
            {"id": 14, "module": "essentials.adsr", "parameters": {"attack": 0.001, "sustain": 0.5}},
            {"id": 15, "module": "essentials.vca"},
            {"id": 16, "module": "essentials.vco", "parameters": {"frequency": 330}},
            {"id": 17, "module": "midi.in", "config": {"endpoint": "all_enabled"}}],
        "connections": [
            {"kind": "signal", "from": {"module": 9, "port": "audio"}, "to": {"module": 11, "port": "audio"}},
            {"kind": "modulation", "from": {"module": 10, "port": "control"},
             "to": {"module": 11, "port": "cutoff"}, "amount": 0.3},
            {"kind": "signal", "from": {"module": 11, "port": "low24"}, "to": {"module": 12, "port": "left"}},
            {"kind": "signal", "from": {"module": 12, "port": "left"}, "to": {"module": 7, "port": "audio"}},
            {"kind": "signal", "from": {"module": 13, "port": "gate"}, "to": {"module": 14, "port": "gate"}},
            {"kind": "signal", "from": {"module": 14, "port": "envelope"}, "to": {"module": 15, "port": "gain_cv"}},
            {"kind": "signal", "from": {"module": 16, "port": "audio"}, "to": {"module": 15, "port": "audio"}}],
        "outputs": [
            {"module": 7, "port": "audio", "bus_channel": 0},
            {"module": 15, "port": "audio", "bus_channel": 1}]})json");
}

// The same sequence with and without unrelated edits: add, connect, disconnect, remove modules
// that never reach the output. With edits=false nothing but renders and telemetry reads run.
static Run unrelated_edits(bool edits) {
    Run run;
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", live_patch()}}), "live patch"));
    CHECK(command({{"type", "noteOn"}, {"note", 60}, {"velocity", 0.8}})["ok"] == true);
    record(run, 40);
    observe(run);
    if (edits) {
        CHECK(ok(command({{"type", "addModule"}, {"moduleId", 20}, {"moduleType", "essentials.vco"}}), "add 20"));
        CHECK(ok(command({{"type", "addModule"}, {"moduleId", 21}, {"moduleType", "essentials.vca"}}), "add 21"));
        CHECK(ok(command({{"type", "connect"}, {"connection", signal(20, "audio", 21, "audio")}}), "connect"));
        CHECK(ok(command({{"type", "connect"}, {"connection", signal(9, "audio", 21, "gain_cv")}}), "tap 9"));
        // A held note and the patch's state survive; the edits bump the generation each time.
        auto held = Json::parse(wsw_telemetry());
        run.telemetry.push_back(held);
    }
    record(run, 3);
    observe(run);
    if (edits) {
        CHECK(ok(command({{"type", "disconnect"}, {"connection", signal(20, "audio", 21, "audio")}}), "disconnect"));
        CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 21}}), "remove 21"));
        CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 20}}), "remove 20"));
    }
    record(run, 60);
    observe(run);
    return run;
}

static void live_edit_continuity() {
    const Run reference = unrelated_edits(false);
    const Run edited = unrelated_edits(true);
    // Bit-identical output on both sides, through the edits and after them.
    CHECK(reference.samples.size() == edited.samples.size());
    CHECK(reference.samples == edited.samples);
    size_t first_difference = 0;
    while (first_difference < reference.samples.size() && first_difference < edited.samples.size() &&
           reference.samples[first_difference] == edited.samples[first_difference])
        ++first_difference;
    if (first_difference != reference.samples.size())
        std::printf("live edit: first differing sample %zu of %zu\n", first_difference, reference.samples.size());
    float loud = 0;
    for (float v : edited.samples) loud = std::fmax(loud, std::fabs(v));
    CHECK(loud > 0.001f); // the comparison is not between two silent runs
    // The LFO's phase carries on: identical to the unedited run, not restarted at zero.
    const auto &before = edited.telemetry[0], &after = edited.telemetry[2];
    CHECK(before["phase"].contains("10") && after["phase"].contains("10"));
    CHECK(after["phase"]["10"] == reference.telemetry[1]["phase"]["10"]);
    if (after["phase"].contains("10")) {
        const double phase = after["phase"]["10"].get<double>();
        CHECK(phase > 0.3); // 43 blocks at 3 Hz; a restarted LFO would read about 0.02
        std::printf("live edit: LFO phase %.4f before edits, %.4f after\n", before["phase"]["10"].get<double>(), phase);
    }
    // The held note is still held, and its envelope still sustains on the same instance.
    CHECK(edited.telemetry[1]["heldNotes"] == Json::array({60}));
    CHECK(after["heldNotes"] == Json::array({60}));
    CHECK(after["envelope"].value("14", 0.f) > 0.4f);
    CHECK(after["envelope"] == reference.telemetry[1]["envelope"]);
}

// After a live edit the same engine still takes params, mod amounts, keys and Web MIDI.
static void live_edit_controls() {
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", live_patch()}}), "live patch"));
    CHECK(command({{"type", "web.midiSources"}, {"sources", Json::array({{{"source", 1}, {"name", "Keys"}}})}})["ok"] ==
          true);
    loudest(20);
    const auto bytes_before = setup_bytes();
    auto reply = command({{"type", "addModule"}, {"moduleId", 30}, {"moduleType", "essentials.lfo"}});
    CHECK(ok(reply, "add 30"));
    CHECK(reply["gen"] == "2");
    CHECK(setup_bytes() >= bytes_before);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["phase"].value("10", -1.) > 0.15); // 21 blocks at 3 Hz: kept, not restarted
    CHECK(command({{"type", "setParam"}, {"moduleId", 9}, {"paramId", "frequency"}, {"value", 220}})["ok"] == true);
    CHECK(command({{"type", "setParam"}, {"moduleId", 30}, {"paramId", "rate"}, {"value", 2}})["ok"] == true);
    Json modulation = {{"kind", "modulation"},
                       {"from", {{"module", 10}, {"port", "control"}}},
                       {"to", {{"module", 11}, {"port", "cutoff"}}}};
    CHECK(ok(command({{"type", "setModAmount"}, {"connection", modulation}, {"amount", 0.6}}), "setModAmount"));
    CHECK(command({{"type", "noteOn"}, {"note", 64}, {"velocity", 0.9}})["ok"] == true);
    CHECK(wsw_midi(1, pack(0x90, 67, 100), 3) == 1); // the keyboard route was rebuilt
    loudest(1);
    auto t = Json::parse(wsw_telemetry());
    CHECK(t["heldNotes"] == Json::array({64}));
    CHECK(t["eventActivity"].value("13:notes", 0.f) == 1.f);
    CHECK(t["eventActivity"].value("17:midi", 0.f) == 1.f);
    CHECK(t["phase"].contains("30")); // the new LFO reports
    loudest(4);                        // parameter smoothing settles
    t = Json::parse(wsw_telemetry());
    CHECK(std::fabs(t["effective_pitch"].value("9", 0.) - 57.) < .02); // 220 Hz on the retained VCO
    CHECK(t["effective"]["11"].contains("cutoff"));                    // the modulated cutoff
    CHECK(loudest(50) > 0.001f);
    // A new cable from the new module ramps in; removing it again keeps the engine.
    Json cable = {{"kind", "modulation"},
                  {"from", {{"module", 30}, {"port", "control"}}},
                  {"to", {{"module", 16}, {"port", "frequency"}}},
                  {"amount", 0.1}};
    CHECK(ok(command({{"type", "connect"}, {"connection", cable}}), "mod connect"));
    loudest(3);
    CHECK(Json::parse(wsw_telemetry())["effective"]["16"].contains("frequency"));
    CHECK(ok(command({{"type", "disconnect"}, {"connection", cable}}), "mod disconnect"));
    CHECK(command({{"type", "noteOff"}, {"note", 64}})["ok"] == true);
    CHECK(Json::parse(wsw_telemetry())["heldNotes"].empty());
}

// VCO -> Output, then remove the VCO: its contribution ramps to zero over 5 ms (240 frames at
// 48 kHz) as a linear gain on the unedited signal, with no step and nothing after it.
static void live_remove_ramp() {
    Json patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2, "settings": {},
        "modules": [{"id": 7, "module": "essentials.output"},
                    {"id": 9, "module": "essentials.vco", "parameters": {"frequency": 50}}],
        "connections": [{"kind": "signal", "from": {"module": 9, "port": "audio"},
                         "to": {"module": 7, "port": "audio"}}]})json");
    Run reference, edited;
    // -6 dB keeps the full-scale VCO below the output limiter's knee, so the ramp is measured linearly.
    const Json level = {{"type", "setOutputGain"}, {"db", -6}};
    fresh_engine();
    CHECK(ok(command(level), "level"));
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", patch}}), "ramp patch"));
    record(reference, 20);
    reference.samples.clear();
    record(reference, 6);
    fresh_engine();
    CHECK(ok(command(level), "level"));
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", patch}}), "ramp patch"));
    record(edited, 20);
    edited.samples.clear();
    CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 9}}), "remove 9"));
    record(edited, 6);
    constexpr uint32_t ramp = 240;
    double worst = 0, largest = 0;
    bool silent_after = true;
    for (uint32_t block = 0; block < 6; ++block)
        for (uint32_t i = 0; i < 128; ++i) {
            const uint32_t frame = block * 128 + i;
            const float f = reference.samples[block * 256 + i], e = edited.samples[block * 256 + i];
            largest = std::max(largest, double(std::fabs(f)));
            if (frame < ramp) worst = std::max(worst, std::fabs(e - f * (1. - double(frame + 1) / ramp)));
            else silent_after &= e == 0.f;
        }
    std::printf("live remove: largest %.4f, worst ramp deviation %.2e\n", largest, worst);
    CHECK(largest > 0.1);
    CHECK(worst < 1e-5);
    CHECK(silent_after);
}

// A removed module keeps rendering as a fading tail only until the ramps finish: the next
// telemetry read settles the layout and frees it (Engine::refresh_latency).
static void live_settle() {
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", live_patch()}}), "live patch"));
    loudest(10);
    (void)wsw_telemetry();
    const auto steady = setup_bytes();
    CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 12}}), "remove delay"));
    const auto transition = setup_bytes();
    CHECK(transition == steady); // the delay is still rendering as a tail
    loudest(1);
    (void)wsw_telemetry();
    CHECK(setup_bytes() == transition); // ramps not finished after 128 frames
    loudest(2);                          // 384 frames > 240
    CHECK(setup_bytes() == transition); // settling happens between renders, not in them
    (void)wsw_telemetry();
    std::printf("live settle: setup bytes %llu with tail, %llu settled\n",
                static_cast<unsigned long long>(transition), static_cast<unsigned long long>(setup_bytes()));
    CHECK(setup_bytes() < transition);
    CHECK(loudest(10) >= 0);
}

// Re-adding a removed ID while its tail fades builds a fresh instance next to the tail
// (Studio never does this through addModule; an applyGraph undo can). A third audible
// generation of one ID inside one fade is A75 busy for replan. The common way to get
// there is two quick config edits to one module; RealEngine would roll a busy edit back,
// so the web engine crossfades instead (path restart), as every edit did before.
static void live_busy() {
    fresh_engine();
    Json patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2, "settings": {},
        "modules": [{"id": 7, "module": "essentials.output"}, {"id": 50, "module": "essentials.vco"},
                    {"id": 51, "module": "essentials.vca"},
                    {"id": 52, "module": "midi.cc_to_cv", "config": {"rows": [{"channel": 1, "controller": 7}]}},
                    {"id": 53, "module": "essentials.lfo", "parameters": {"rate": 1}}],
        "connections": [
            {"kind": "signal", "from": {"module": 50, "port": "audio"}, "to": {"module": 51, "port": "audio"}},
            {"kind": "signal", "from": {"module": 52, "port": "cc1"}, "to": {"module": 51, "port": "gain_cv"}},
            {"kind": "signal", "from": {"module": 51, "port": "audio"}, "to": {"module": 7, "port": "audio"}}]})json");
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", patch}}), "busy patch"));
    loudest(40);
    // LFO 53's phase tells the paths apart: a replan keeps it, a crossfade starts it at zero.
    auto lfo = [] { return Json::parse(wsw_telemetry())["phase"].value("53", -1.); };
    CHECK(lfo() > 0.05); // 40 blocks at 1 Hz is 0.107
    const auto cable = signal(50, "audio", 51, "audio");
    const auto steady = setup_bytes();
    CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 50}}), "remove 50"));
    CHECK(ok(command({{"type", "addModule"}, {"moduleId", 50}, {"moduleType", "essentials.vco"}}), "re-add 50"));
    CHECK(setup_bytes() > steady); // the old VCO's tail and the new VCO, side by side
    CHECK(ok(command({{"type", "connect"}, {"connection", cable}}), "reconnect 50"));
    loudest(1); // both are audible now: one fading out, one fading in
    CHECK(ok(command({{"type", "removeModule"}, {"moduleId", 50}}), "remove 50 again"));
    auto reply = command({{"type", "applyGraph"}, {"patch", patch}});
    CHECK(ok(reply, "third generation"));
    CHECK(reply["gen"] == "6");
    CHECK(reply["result"] == Json({{"path", "restart"}, {"replaced", Json::array()}, {"unapplied", Json::array()}}));
    loudest(1);
    CHECK(lfo() < 0.01); // one block from zero at 1 Hz is 0.003
    loudest(40);
    (void)wsw_telemetry();
    // Legacy CC rows in config are data (migrate_io_module, as Session::execution): a row edit is a
    // live data edit on the kept instance, not a replacement.
    auto changed = patch;
    changed["modules"][3]["config"]["rows"][0]["controller"] = 8;
    reply = command({{"type", "applyGraph"}, {"patch", changed}});
    CHECK(ok(reply, "row edit 52"));
    CHECK(reply["result"] == Json({{"path", "live"}, {"replaced", Json::array()}, {"unapplied", Json::array()}}));
    reply = command({{"type", "applyGraph"}, {"patch", changed}});
    CHECK(ok(reply, "reapply") && reply["result"]["path"] == "live" && reply["result"]["replaced"] == Json::array());
    // Two quick tempo edits on a Groove that plays into the output (the sidecar's A78 case):
    // RealEngine sends a queued applyGraph as soon as the previous reply arrives, so no
    // block need run in between, and the second replacement finds the first still fading.
    auto groove = [](int bpm) {
        return Json{{"id", 2}, {"module", "sequencing.groove"},
                    {"config", {{"version", 1}, {"bpm", bpm},
                                {"tracks", Json::array({{{"steps", Json::array({{{"kind", "note"}, {"key", 60},
                                                                                 {"velocity", 1}}})}}})}}}};
    };
    Json tempo = {{"format", "wirescape.native.patch"}, {"version", 2}, {"settings", Json::object()},
                  {"modules", Json::array({{{"id", 1}, {"module", "essentials.output"}}, groove(120),
                                           {{"id", 53}, {"module", "essentials.lfo"}, {"parameters", {{"rate", 1}}}}})},
                  {"connections", Json::array({signal(2, "t1_mod1", 1, "audio")})}};
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", tempo}}), "groove patch"));
    loudest(40);
    CHECK(lfo() > 0.05);
    auto bpm = [&](int value) {
        auto p = tempo;
        p["modules"][1] = groove(value);
        return command({{"type", "applyGraph"}, {"patch", p}});
    };
    reply = bpm(160);
    CHECK(ok(reply, "bpm 160"));
    CHECK(reply["result"] == Json({{"path", "live"}, {"replaced", Json::array({2})}, {"unapplied", Json::array()}}));
    reply = bpm(200);
    CHECK(ok(reply, "bpm 200"));
    std::printf("live busy: second tempo edit %s\n", reply["result"].dump().c_str());
    CHECK(reply["result"] == Json({{"path", "restart"}, {"replaced", Json::array({2})}, {"unapplied", Json::array()}}));
    loudest(1);
    CHECK(lfo() < 0.01); // one block from zero at 1 Hz is 0.003
    loudest(40);
    (void)wsw_telemetry();
    reply = bpm(200);
    CHECK(ok(reply, "bpm 200 again") && reply["result"]["path"] == "live" && reply["result"]["replaced"] == Json::array());
    // Once the fade is over, the same edit is live again.
    reply = bpm(240);
    CHECK(reply["result"] == Json({{"path", "live"}, {"replaced", Json::array({2})}, {"unapplied", Json::array()}}));
    loudest(1);
    CHECK(lfo() > 0.05);
    CHECK(loudest(4) >= 0);
}

// applyGraph: same namespace, live replan, param diff as live events, `unapplied` when the
// queue is full, and the crossfade when replan refuses.
static void live_apply_graph() {
    fresh_engine();
    auto document = live_patch();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", document}}), "live patch"));
    CHECK(command({{"type", "noteOn"}, {"note", 60}, {"velocity", 0.8}})["ok"] == true);
    loudest(30);
    const double phase_before = Json::parse(wsw_telemetry())["phase"].value("10", -1.);
    // A param change on a kept instance, a MIDI endpoint change and a new module.
    auto next = document;
    next["modules"][1]["parameters"]["frequency"] = 220; // VCO 9
    next["modules"][9]["config"]["endpoint"] = "Pads";   // midi.in 17
    next["modules"].push_back({{"id", 40}, {"module", "essentials.noise"}});
    auto reply = command({{"type", "applyGraph"}, {"patch", next}});
    CHECK(ok(reply, "applyGraph"));
    CHECK(reply["gen"] == "2");
    // midi.in's endpoint is routing (its construction bytes are empty), so nothing is replaced.
    CHECK(reply["result"] == Json({{"path", "live"}, {"replaced", Json::array()}, {"unapplied", Json::array()}}));
    loudest(4);
    auto t = Json::parse(wsw_telemetry());
    CHECK(std::fabs(t["effective_pitch"].value("9", 0.) - 57.) < .02);
    CHECK(t["phase"].value("10", -1.) > phase_before); // kept, not restarted
    CHECK(t["heldNotes"] == Json::array({60}));
    // Fill producer 0's queue, then applyGraph: every change from the first refusal on is
    // unapplied, and the document keeps its old value (a later applyGraph still sees the diff).
    int queued = 0;
    while (queued < 4096 &&
           command({{"type", "setParam"}, {"moduleId", 9}, {"paramId", "frequency"}, {"value", 220}})["ok"] == true)
        ++queued;
    std::printf("live applyGraph: %d param events fill the queue\n", queued);
    CHECK(queued > 0 && queued < 4096);
    auto full = next;
    full["modules"][1]["parameters"]["frequency"] = 330; // VCO 9
    full["modules"][2]["parameters"]["rate"] = 5;        // LFO 10, later in document order
    reply = command({{"type", "applyGraph"}, {"patch", full}});
    CHECK(ok(reply, "applyGraph (full)"));
    CHECK(reply["gen"] == "3");
    CHECK(reply["result"]["path"] == "live");
    CHECK(reply["result"]["replaced"] == Json::array());
    CHECK(reply["result"]["unapplied"] == Json::array({{{"moduleId", 9}, {"paramId", "frequency"}},
                                                       {{"moduleId", 10}, {"paramId", "rate"}}}));
    loudest(4);
    CHECK(std::fabs(Json::parse(wsw_telemetry())["effective_pitch"].value("9", 0.) - 57.) < .02); // still 220 Hz
    // One free slot: the first change applies, the later one is unapplied.
    for (int i = 0; i + 1 < queued; ++i)
        CHECK(command({{"type", "setParam"}, {"moduleId", 9}, {"paramId", "frequency"}, {"value", 220}})["ok"] == true);
    reply = command({{"type", "applyGraph"}, {"patch", full}});
    CHECK(reply["result"]["unapplied"] == Json::array({{{"moduleId", 10}, {"paramId", "rate"}}}));
    loudest(4);
    CHECK(std::fabs(Json::parse(wsw_telemetry())["effective_pitch"].value("9", 0.) - 64.02) < .02); // 330 Hz
    reply = command({{"type", "applyGraph"}, {"patch", full}});
    CHECK(reply["result"]["unapplied"] == Json::array());
    // Settings that change engine limits refuse the replan: the crossfade restarts every
    // instance (path restart), held notes are released, and the LFO starts again.
    auto reseeded = full;
    reseeded["settings"]["seed"] = 7;
    reply = command({{"type", "applyGraph"}, {"patch", reseeded}});
    CHECK(ok(reply, "applyGraph (restart)"));
    CHECK(reply["result"] == Json({{"path", "restart"}, {"replaced", Json::array()}, {"unapplied", Json::array()}}));
    loudest(1);
    t = Json::parse(wsw_telemetry());
    CHECK(t["heldNotes"].empty());
    CHECK(t["phase"].value("10", 1.) < .02); // one block at 5 Hz from zero is 0.013
    CHECK(loudest(20) > 0.001f);
    // Refusals leave graph and generation alone; loadGraph still restarts.
    const auto gen = reply["gen"];
    auto invalid = full;
    invalid["modules"].push_back({{"id", 41}, {"module", "osc.in"}});
    reply = command({{"type", "applyGraph"}, {"patch", invalid}});
    CHECK(reply["code"] == "unknown-module" && reply["gen"] == gen);
    reply = command({{"type", "loadGraph"}, {"patch", document}});
    CHECK(ok(reply, "loadGraph") && !reply.contains("result"));
}

// subscribeReadouts and telemetry.readouts mean what they mean on the sidecar (ENGINE_PROTOCOL).
static void readout_subscription() {
    const Json patch = Json::parse(R"json({
        "format": "wirescape.native.patch", "version": 2,
        "modules": [{"id": 1, "module": "essentials.output"}, {"id": 2, "module": "essentials.shape_lfo"}],
        "connections": []})json");
    auto subscribe = [](const Json &ids) { return command({{"type", "subscribeReadouts"}, {"moduleIds", ids}}); };
    // Only modules that declare readouts list them in the catalogue.
    const auto catalogue = Json::parse(wsw_catalogue());
    for (const auto &m : catalogue["modules"]) {
        if (m["id"] == "essentials.output") CHECK(!m.contains("readouts"));
        if (m["id"] == "essentials.shape_lfo") CHECK(m.contains("readouts") && m["readouts"][0]["id"] == "phase");
    }
    CHECK(command({{"type", "loadGraph"}, {"patch", patch}})["ok"] == true);
    loudest(1);
    CHECK(!Json::parse(wsw_telemetry()).contains("readouts")); // nothing without a subscription
    const auto generation = command({{"type", "panic"}})["gen"];
    const auto reply = subscribe(Json::array({2}));
    CHECK(reply["ok"] == true && reply["gen"] == generation); // no graph change
    loudest(1);
    const auto values = Json::parse(wsw_telemetry())["readouts"];
    CHECK(values.contains("2") && values["2"].contains("phase") && values["2"]["phase"].is_number());
    CHECK(Json::parse(wsw_telemetry())["readouts"] == Json::object()); // no new frame: present, empty
    // A refused list keeps the previous one.
    CHECK(subscribe(Json::array({99}))["code"] == "not-found");
    CHECK(subscribe(Json::array({1, 1, 1, 1, 1, 1, 1, 1, 1}))["code"] == "limit");
    CHECK(subscribe("2")["code"] == "invalid");
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["readouts"].contains("2"));
    // An edit keeps the subscription, a new document and an empty list end it.
    CHECK(command({{"type", "addModule"}, {"moduleId", 3}, {"moduleType", "essentials.vco"}})["ok"] == true);
    loudest(1);
    CHECK(Json::parse(wsw_telemetry())["readouts"].contains("2"));
    CHECK(subscribe(Json::array())["ok"] == true);
    loudest(1);
    CHECK(!Json::parse(wsw_telemetry()).contains("readouts"));
    CHECK(subscribe(Json::array({2}))["ok"] == true);
    CHECK(command({{"type", "loadGraph"}, {"patch", patch}})["ok"] == true);
    loudest(1);
    CHECK(!Json::parse(wsw_telemetry()).contains("readouts"));
}

// Config::prepare_like: a live edit's candidate skips module prepare for the instances replan keeps.
// Heavy modules (Tape, Spectral Blur, Lush Reverb) in a chain, the same unrelated edits as above: the output is
// bit-identical with no edits, with edits, and with edits built the old way (every module prepared).
static Json heavy_patch() {
    const auto catalogue = Json::parse(wsw_catalogue());
    auto ports = [&](const std::string &id, const char *direction) {
        for (const auto &m : catalogue["modules"])
            if (m["id"] == id)
                for (const auto &p : m["ports"])
                    if (p["direction"] == direction && p["kind"] == "signal" && p["hint"] == "audio") return p["id"];
        return Json(nullptr);
    };
    Json patch = {{"format", "wirescape.native.patch"}, {"version", 2}, {"settings", Json::object()},
                  {"modules", Json::array({{{"id", 1}, {"module", "essentials.vco"}, {"parameters", {{"frequency", 150}}}},
                                           {{"id", 2}, {"module", "essentials.tape"}},
                                           {{"id", 3}, {"module", "fx.spectral_blur"}},
                                           {{"id", 4}, {"module", "essentials.lush_reverb"}},
                                           {{"id", 5}, {"module", "essentials.output"}}})},
                  {"connections", Json::array()}};
    Json from = {1, "audio"};
    const std::pair<uint32_t, std::string> chain[] = {{2, "essentials.tape"}, {3, "fx.spectral_blur"},
                                                      {4, "essentials.lush_reverb"}};
    for (const auto &[n, id] : chain) {
        const auto in = ports(id, "input"), out = ports(id, "output");
        CHECK(!in.is_null() && !out.is_null());
        if (in.is_null() || out.is_null()) continue;
        patch["connections"].push_back(signal(from[0].get<uint32_t>(), from[1].get<std::string>().c_str(), n,
                                              in.get<std::string>().c_str()));
        from = {n, out};
    }
    patch["connections"].push_back(signal(from[0].get<uint32_t>(), from[1].get<std::string>().c_str(), 5, "audio"));
    return patch;
}
static Run heavy_edits(int mode) { // 0: no edits, 1: edits, 2: edits without prepare_like
    Run run;
    fresh_engine();
    if (mode == 2) wsw_reuse_prepared(false);
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", heavy_patch()}}), "heavy patch"));
    record(run, 40);
    double build = 0;
    if (mode) {
        CHECK(ok(command({{"type", "addModule"}, {"moduleId", 20}, {"moduleType", "essentials.vco"}}), "add 20"));
        build += wsw_profile()[2];
        CHECK(ok(command({{"type", "addModule"}, {"moduleId", 21}, {"moduleType", "essentials.vca"}}), "add 21"));
        CHECK(ok(command({{"type", "connect"}, {"connection", signal(20, "audio", 21, "audio")}}), "connect"));
        auto graph = Json::parse(R"({"type":"applyGraph"})");
        auto patch = heavy_patch();
        patch["modules"][0]["parameters"]["frequency"] = 151;
        graph["patch"] = patch;
        auto reply = command(graph);
        CHECK(ok(reply, "applyGraph") && reply["result"]["path"] == "live");
    }
    record(run, 60);
    std::printf("heavy edits mode %d: build of the first edit %.2f ms\n", mode, build);
    return run;
}
static void live_reuse() {
    const Run plain = heavy_edits(0), reused = heavy_edits(1), full = heavy_edits(2);
    CHECK(reused.samples == full.samples);
    // Untouched modules stay bit-identical until the applyGraph's frequency change reaches the VCO.
    CHECK(std::equal(plain.samples.begin(), plain.samples.begin() + 40 * 256, reused.samples.begin()));
    float loud = 0;
    for (float v : reused.samples) loud = std::fmax(loud, std::fabs(v));
    CHECK(loud > 0.01);
    wsw_reuse_prepared(true);
}

// applyGraph that only changes parameter values, modulation amounts or ui takes no new graph (retune): it sounds
// exactly like setParam + setModAmount, and the generation still advances.
static Run retune_run(bool graph) {
    Run run;
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", live_patch()}}), "retune patch"));
    record(run, 30);
    const auto before = command({{"type", "subscribeReadouts"}, {"moduleIds", Json::array()}})["gen"];
    if (graph) {
        auto patch = live_patch();
        patch["modules"][3]["parameters"]["cutoff"] = 1200;
        patch["connections"][1]["amount"] = 0.5;
        patch["ui"] = {{"positions", {{"7", {10, 20}}}}};
        const auto reply = command({{"type", "applyGraph"}, {"patch", patch}});
        CHECK(ok(reply, "retune") && reply["result"] == Json({{"path", "live"}, {"replaced", Json::array()},
                                                              {"unapplied", Json::array()}}));
        CHECK(reply["gen"] != before);
    } else {
        CHECK(ok(command({{"type", "setParam"}, {"moduleId", 11}, {"paramId", "cutoff"}, {"value", 1200}}), "p"));
        auto mod = live_patch()["connections"][1];
        CHECK(ok(command({{"type", "setModAmount"}, {"connection", mod}, {"amount", 0.5}}), "m"));
    }
    record(run, 60);
    return run;
}
static void live_retune() {
    const Run direct = retune_run(false), graph = retune_run(true);
    CHECK(direct.samples == graph.samples);
}

static int live_edits() {
    CHECK(wsw_init(48000) == 1);
    auto catalogue = Json::parse(wsw_catalogue());
    CHECK(catalogue["capabilities"] == Json::array({"applyGraph", "telemetry.readouts", "transport", "outputGain"}));
    live_edit_continuity();
    live_edit_controls();
    live_remove_ramp();
    live_settle();
    live_busy();
    live_apply_graph();
    readout_subscription();
    live_reuse();
    live_retune();
    wsw_shutdown();
    std::printf(failures ? "web live edits: %d failure(s)\n" : "web live edits: ok\n", failures);
    return failures ? 1 : 0;
}

// ---- Data slots, transport and output level (setData, setTransport, setOutputGain) -----------------
static double rms(int blocks) {
    double sum = 0;
    for (int i = 0; i < blocks; ++i) {
        const float *left = wsw_render(128);
        const float *right = wsw_right();
        for (int j = 0; j < 128; ++j) sum += double(left[j]) * left[j] + double(right[j]) * right[j];
    }
    return std::sqrt(sum / (blocks * 256.));
}
static std::vector<float> capture(int blocks) {
    std::vector<float> out;
    for (int i = 0; i < blocks; ++i) {
        const float *left = wsw_render(128);
        const float *right = wsw_right();
        out.insert(out.end(), left, left + 128);
        out.insert(out.end(), right, right + 128);
    }
    return out;
}
static Json demo(const std::string &modules, const char *file) { return load(modules + "/" + file).at("patch"); }
static Json set_data(uint32_t id, const char *slot, const Json &value) {
    return command({{"type", "setData"}, {"moduleId", id}, {"slot", slot}, {"value", value}});
}
// Two runs of one patch; the second gets `edit` after `before` blocks. Returns {unedited, edited} after it.
template <class Edit> static std::pair<std::vector<float>, std::vector<float>> ab(const Json &patch, int before,
                                                                                  int after, Edit edit,
                                                                                  const Json &start = nullptr) {
    std::pair<std::vector<float>, std::vector<float>> result;
    for (int run = 0; run < 2; ++run) {
        fresh_engine();
        CHECK(ok(command({{"type", "loadGraph"}, {"patch", patch}}), "ab load"));
        if (!start.is_null()) {
            capture(4);
            for (const auto &c : start) {
                CHECK(ok(command(c), "ab start"));
                capture(1);
            }
        }
        capture(before);
        if (run == 1) edit();
        (run ? result.second : result.first) = capture(after);
    }
    return result;
}

static int data_edits(const std::string &modules) {
    CHECK(wsw_init(48000) == 1);
    const auto catalogue = Json::parse(wsw_catalogue());
    std::map<std::string, Json> slots;
    for (const auto &m : catalogue["modules"])
        if (m.contains("data_slots")) slots[m["id"].get<std::string>()] = m["data_slots"];
    CHECK(slots["essentials.sequencer"] == Json::array({"pattern"}));
    CHECK(slots["essentials.drum_machine"] == Json::array({"pattern"}));
    CHECK(slots["sequencing.groove"] == Json::array({"pattern"}));
    const auto capabilities = catalogue["capabilities"];
    CHECK(std::find(capabilities.begin(), capabilities.end(), "transport") != capabilities.end());
    CHECK(std::find(capabilities.begin(), capabilities.end(), "outputGain") != capabilities.end());

    // Sequencer (local/sequencer_check.py A-D, in the web engine).
    const auto melody_patch = demo(modules, "sequencer/demos/first-melody.json");
    const auto melody = melody_patch["modules"][0]["data"]["pattern"];
    auto empty_patch = melody_patch;
    empty_patch["modules"][0]["data"] = {{"pattern", Json::object()}};
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", melody_patch}}), "melody"));
    const double melody_level = rms(400);
    CHECK(ok(set_data(1, "pattern", Json::object()), "empty pattern"));
    rms(560); // the last note's release (local/sequencer_check.py measures the last of 2.5 s)
    const double emptied = rms(375);
    std::printf("sequencer: melody rms %.4f, after setData {} %.6f\n", melody_level, emptied);
    CHECK(melody_level > 0.01);
    CHECK(emptied < 1e-4);
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", empty_patch}}), "empty load"));
    CHECK(rms(400) < 1e-4); // the stored (empty) data loads
    CHECK(ok(set_data(1, "pattern", melody), "melody data"));
    CHECK(rms(400) > 0.01);
    // An invalid edit is refused and leaves the melody playing.
    auto bad = melody;
    bad["t1_steps"][0]["gate"] = 0;
    const auto refused = set_data(1, "pattern", bad);
    CHECK(refused["ok"] == false && refused["code"] == "invalid");
    CHECK(set_data(1, "nope", Json::object())["code"] == "invalid");
    CHECK(rms(400) > 0.01);
    // Transport: stopped is silent, playing again is audible; tempo and beat are reported.
    CHECK(ok(command({{"type", "setTransport"}, {"playing", false}}), "stop"));
    rms(560);
    const double halted = rms(375);
    std::printf("sequencer: stopped rms %.6f\n", halted);
    CHECK(halted < 1e-4);
    auto status = Json::parse(wsw_status());
    CHECK(status["transport"]["playing"] == false && status["transport"]["bpm"] == 120.);
    CHECK(ok(command({{"type", "setTransport"}, {"playing", true}, {"bpm", 90}}), "play"));
    CHECK(rms(400) > 0.01);
    status = Json::parse(wsw_status());
    CHECK(status["transport"]["playing"] == true && status["transport"]["bpm"] == 90.);
    CHECK(status["transport"]["beat"].get<double>() > 0);
    CHECK(command({{"type", "setTransport"}, {"bpm", 400}})["code"] == "refused");
    // An edit keeps the live transport; loadGraph takes it from the document.
    CHECK(ok(command({{"type", "addModule"}, {"moduleId", 40}, {"moduleType", "essentials.lfo"}}), "edit"));
    CHECK(Json::parse(wsw_status())["transport"]["bpm"] == 90.);
    auto stopped = melody_patch;
    stopped["settings"]["transport"] = {{"bpm", 100}, {"playing", false}};
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", stopped}}), "stopped doc"));
    status = Json::parse(wsw_status());
    CHECK(status["transport"]["bpm"] == 100. && status["transport"]["playing"] == false);
    rms(20); // the replaced graph's 10 ms crossfade
    const double stopped_level = rms(400);
    std::printf("sequencer: loaded stopped rms %.6f\n", stopped_level);
    CHECK(stopped_level < 1e-4);

    // setData changes the sound from the moment it is sent; applyGraph with changed data does too.
    auto transposed = melody;
    for (auto &step : transposed["t1_steps"])
        if (step.contains("keys")) for (auto &k : step["keys"]) k = k.get<int>() + 7;
    auto [plain, edited] = ab(melody_patch, 100, 300, [&] { CHECK(ok(set_data(1, "pattern", transposed), "t")); });
    CHECK(plain != edited);
    auto graph = melody_patch;
    graph["modules"][0]["data"]["pattern"] = transposed;
    auto [plain2, applied] = ab(melody_patch, 100, 300, [&] {
        auto reply = command({{"type", "applyGraph"}, {"patch", graph}});
        CHECK(ok(reply, "applyGraph data") && reply["result"]["path"] == "live");
    });
    CHECK(applied == edited); // the same edit by either route sounds the same

    // Drum Machine: the demo beat is audible, setData {} silences it, and back.
    const auto beat_patch = demo(modules, "drum_machine/demos/basic-beat.json");
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", beat_patch}}), "beat"));
    const double beat = rms(800);
    CHECK(ok(set_data(1, "pattern", Json::object()), "no beat"));
    rms(200);
    const double no_beat = rms(800);
    std::printf("drum machine: beat rms %.4f, after setData {} %.6f\n", beat, no_beat);
    CHECK(beat > 0.01 && no_beat < 1e-4);
    CHECK(ok(set_data(1, "pattern", beat_patch["modules"][0]["data"]["pattern"]), "beat back"));
    CHECK(rms(800) > 0.01);

    // Groove: the legacy config becomes data on load; a live pattern edit changes the sound.
    const auto groove_patch = demo(modules, "groove/demos/transport.json");
    auto pattern = wirescape::document::groove_legacy_pattern_value(groove_patch["modules"][0]["config"], 1);
    auto changed = pattern;
    // The demo's Groove gates a VCA (its pitch is not cabled): move the note from step 1 to step 5.
    const bool found = changed["steps_1"].size() > 4 && changed["steps_1"][0].value("kind", "") == "note";
    if (found) {
        changed["steps_1"][4] = changed["steps_1"][0];
        changed["steps_1"][0] = Json::object();
    }
    CHECK(found);
    const Json start = Json::array({{{"type", "setParam"}, {"moduleId", 1}, {"paramId", "run"}, {"value", 1}},
                                     {{"type", "setParam"}, {"moduleId", 1}, {"paramId", "run"}, {"value", 0}}});
    auto [groove_plain, groove_edited] = ab(groove_patch, 20, 400, [&] {
        CHECK(ok(set_data(1, "pattern", changed), "groove"));
    }, start);
    double level = 0;
    for (float v : groove_plain) level = std::max(level, double(std::fabs(v)));
    std::printf("groove: peak %.4f, edited differs %d\n", level, int(groove_plain != groove_edited));
    CHECK(level > 0.01);
    CHECK(groove_plain != groove_edited);

    // Output level: unity below -1 dBFS is bit-exact; -6 dB halves it; +12 dB is limited, never above 1.
    auto [unity, quieter] = ab(melody_patch, 100, 200, [&] {
        CHECK(ok(command({{"type", "setOutputGain"}, {"db", -6.0206}}), "gain"));
    });
    double ratio_num = 0, ratio_den = 0;
    for (size_t i = 256; i < unity.size(); ++i) ratio_num += std::fabs(quieter[i]), ratio_den += std::fabs(unity[i]);
    CHECK(std::fabs(ratio_num / ratio_den - 0.5) < 0.01);
    CHECK(Json::parse(wsw_status())["outputGainDb"].get<double>() < -6);
    CHECK(ok(command({{"type", "setOutputGain"}, {"db", 12}}), "loud"));
    float loudest_sample = 0;
    for (float v : capture(400)) loudest_sample = std::max(loudest_sample, std::fabs(v));
    CHECK(loudest_sample <= 1.f && loudest_sample > 0.5f);
    CHECK(command({{"type", "setOutputGain"}, {"db", 20}})["code"] == "refused");
    CHECK(ok(command({{"type", "setOutputGain"}, {"db", 0}}), "unity"));
    CHECK(!Json::parse(wsw_status()).contains("outputGainDb"));

    // Pattern Generator -> Sequencer (afro house demo) still plays.
    fresh_engine();
    CHECK(ok(command({{"type", "loadGraph"}, {"patch", demo(modules, "pattern_generator/demos/afro-house-groove.json")}}),
             "generator"));
    CHECK(rms(800) > 0.01);
    wsw_shutdown();
    std::printf(failures ? "web data: %d failure(s)\n" : "web data: ok\n", failures);
    return failures ? 1 : 0;
}

// ---- Commit cost (web_engine_tests --bench patch.json): where a structural edit spends its time ----------
static int bench(const std::string &path) {
    CHECK(wsw_init(48000) == 1);
    auto doc = load(path);
    Json patch = doc.contains("patch") ? doc["patch"] : doc;
    patch.erase("ui");
    using Clock = std::chrono::steady_clock;
    auto timed = [](const char *what, const Json &c) {
        const auto t = Clock::now();
        const auto reply = command(c);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t).count();
        const double *p = wsw_profile();
        std::printf("%-28s %7.2f ms  (execution %.2f, plan %.2f, build %.2f, replan %.2f, reconcile %.2f) %s\n", what,
                    ms, p[0], p[1], p[2], p[3], p[4], reply["ok"] == true ? "" : reply.dump().c_str());
        loudest(8);
        (void)wsw_telemetry();
        return ms;
    };
    timed("loadGraph", {{"type", "loadGraph"}, {"patch", patch}});
    loudest(400);
    for (int i = 0; i < 3; ++i) timed("applyGraph (no change)", {{"type", "applyGraph"}, {"patch", patch}});
    auto changed = patch;
    for (auto &m : changed["modules"])
        if (m["module"] == "essentials.lfo") {
            m["parameters"]["rate"] = 0.37;
            break;
        }
    timed("applyGraph (one parameter)", {{"type", "applyGraph"}, {"patch", changed}});
    uint32_t id = 0;
    for (const auto &m : patch["modules"]) id = std::max(id, m["id"].get<uint32_t>());
    timed("addModule (LFO)", {{"type", "addModule"}, {"moduleId", id + 1}, {"moduleType", "essentials.lfo"}});
    timed("removeModule (LFO)", {{"type", "removeModule"}, {"moduleId", id + 1}});
    const auto cable = patch["connections"][0];
    timed("disconnect", {{"type", "disconnect"}, {"connection", cable}});
    timed("connect", {{"type", "connect"}, {"connection", cable}});
    // Each module of the patch alone with an Output: its share of `build`.
    std::vector<std::pair<double, std::string>> costs;
    for (const auto &m : patch["modules"]) {
        if (m["module"] == "essentials.output") continue;
        Json one = {{"format", "wirescape.native.patch"}, {"version", 2}, {"settings", patch.value("settings", Json::object())},
                    {"modules", Json::array({m, {{"id", 9999}, {"module", "essentials.output"}}})},
                    {"connections", Json::array()}};
        if (command({{"type", "loadGraph"}, {"patch", one}})["ok"] != true) continue;
        costs.push_back({wsw_profile()[2], m["module"].get<std::string>() + " #" + m["id"].dump()});
    }
    std::sort(costs.rbegin(), costs.rend());
    for (size_t i = 0; i < std::min<size_t>(costs.size(), 14); ++i)
        std::printf("  build alone %6.2f ms  %s\n", costs[i].first, costs[i].second.c_str());
    wsw_shutdown();
    return failures ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--macro-44100") return macro_rate(44100);
    if (argc > 1 && std::string(argv[1]) == "--macro-48000") return macro_rate(48000);
    if (argc > 2 && std::string(argv[1]) == "--midi") return midi_ingress(argv[2]);
    if (argc > 1 && std::string(argv[1]) == "--live") return live_edits();
    if (argc > 2 && std::string(argv[1]) == "--data") return data_edits(argv[2]);
    if (argc > 2 && std::string(argv[1]) == "--bench") return bench(argv[2]);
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
        input.close(); // Windows cannot delete a file that is still open.
        recheck.close();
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

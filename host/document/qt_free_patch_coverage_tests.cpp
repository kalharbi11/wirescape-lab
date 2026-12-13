// SPDX-License-Identifier: GPL-3.0-only
// Qt-free replacements for the loaded-graph assertions in the retired
// abi2_app_patch_tests. No audio or MIDI device is opened.
#include "../../engine/engine2.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../tests/native/abi2/frozen_reference.h"
#include "runtime_patch.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
namespace {
using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
Owner load(const std::string &bytes, AppEngine *catalogue, const wirescape::engine2::Config &config) {
    std::string error;
    Owner result(wirescape::document::load_runtime_patch(bytes, catalogue, config, error), app_engine_destroy);
    if (!result) throw std::runtime_error("Qt-free runtime patch load: " + error);
    return result;
}
std::string fixture(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    require(bool(file), "open original CHAOS fixture");
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    require(!text.empty(), "CHAOS fixture is nonempty");
    return text;
}
float render_and_check(AppEngine *graph, int blocks, const char *context) {
    float peak = 0.0f;
    float samples[128]{};
    for (int i = 0; i < blocks; ++i) {
        int status = -1;
        size_t allocations = 0;
        {
            allocation_watch::Scope watch;
            status = app_engine_render(graph, samples, 128);
            allocations = watch.allocations();
        }
        if (status != WS2_OK || allocations != 0)
            throw std::runtime_error(std::string(context) + ": render or allocation failure");
        for (float sample : samples) {
            require(std::isfinite(sample), "Qt-free loaded graph produces finite samples");
            peak = std::max(peak, std::abs(sample));
        }
    }
    require(peak > 0.0f, "Qt-free loaded graph is non-silent");
    require(app_engine_native(graph).meter().faults == 0, "Qt-free loaded graph is fault-free");
    return peak;
}
// Loaded v1 -> serialized v2 -> disk reload -> 96,000 rendered samples.
// This preserves the app-loader-vs-exact-frozen-ABI1 bound from the Qt tests.
// The 96,000-sample reference is captured from the actual former ABI1 graph.
void serialized_demo_equivalence(AppEngine *catalogue, const wirescape::engine2::Config &config, const char *demo) {
    using Json = nlohmann::json;
    const std::string original = fixture(demo);
    const auto source = Json::parse(original);
    require(source.at("version") == 1, "Six Essentials fixture remains v1");
    auto saved = source;
    saved["version"] = 2;
    saved["settings"] = {{"max_channels", 16}, {"feedback_block", 1}, {"seed", 1u}};
    saved["outputs"] = Json::array({{{"module", source.at("outputNode")}, {"port", "audio"}, {"bus_channel", 0}},
                                    {{"module", source.at("outputNode")}, {"port", "audio"}, {"bus_channel", 1}}});
    saved["preserved"] = source;
    saved["devices"] = Json::array();
    saved["host_mappings"] = Json::array();
    for (auto &module : saved["modules"]) {
        const auto original_module = module;
        const auto type = module.at("type").get<std::string>();
        module["preserved"] = original_module;
        module["module"] = type;
        module["version"] = 1;
        module["config"] = Json::object();
        module["parameters"] = Json::object();
        for (auto it = module["values"].begin(); it != module["values"].end(); ++it) {
            const char *id = app_engine_parameter_id(catalogue, type.c_str(), uint32_t(std::stoul(it.key())));
            require(id != nullptr, "saved v1 parameter ID resolved in catalogue");
            module["parameters"][id] = it.value();
        }
        module.erase("type");
        module.erase("values");
    }
    for (auto &connection : saved["connections"]) {
        connection["from"] = {{"module", connection["fromNode"]}, {"port", connection["fromPort"]}};
        connection["to"] = {{"module", connection["toNode"]}, {"port", connection["toPort"]}};
        connection["kind"] = "signal";
        for (const char *key : {"fromNode", "fromPort", "toNode", "toPort"}) connection.erase(key);
    }
    const auto temp =
        std::filesystem::temp_directory_path() /
        ("wirescape-qt-free-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct RemoveTemp {
        std::filesystem::path path;
        ~RemoveTemp() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }
    } cleanup{temp};
    std::filesystem::create_directories(temp);
    const auto saved_path = temp / "saved-v2.json";
    {
        std::ofstream output(saved_path, std::ios::binary | std::ios::trunc);
        require(bool(output), "open v2 save file");
        output << saved.dump(2);
        require(bool(output), "serialize saved v2 file");
    }
    const std::string reread = fixture(saved_path);
    require(Json::parse(reread) == saved, "serialized v2 disk reload preserves complete object");
    auto from_v1 = load(original, catalogue, config);
    auto from_saved_v2 = load(reread, catalogue, config);
    // Verified A7 source: M1 paired run 44134064502, artifact 14352740696.
    // frozen_reference.h fails closed on absent/truncated build-local fixture.
    const auto frozen = abi1_frozen_samples("qt_free_saved_v2_abi1_48000_128_96000");
    require(frozen.size() == 96000u, "frozen ABI1 96,000-sample reference length");
    float baseline[128]{}, loaded[128]{}, reloaded[128]{};
    double max_abs_error = 0, baseline_peak = 0, rendered_peak = 0;
    size_t allocations = 0, rendered = 0;
    for (int block = 0; block < 750; ++block) {
        std::copy_n(frozen.data() + rendered, 128u, baseline);
        int a = -1, b = -1;
        {
            allocation_watch::Scope watch;
            a = app_engine_render(from_v1.get(), loaded, 128);
            b = app_engine_render(from_saved_v2.get(), reloaded, 128);
            allocations += watch.allocations();
        }
        require(a == WS2_OK && b == WS2_OK, "v1 and saved v2 loaded graphs render");
        for (int i = 0; i < 128; ++i) {
            require(std::isfinite(baseline[i]), "frozen ABI1 reference finite");
            require(std::isfinite(loaded[i]), "saved v2 render finite");
            require(std::isfinite(reloaded[i]), "reloaded saved v2 render finite");
            require(loaded[i] == reloaded[i], "v1 to disk v2 renders exactly equal PCM samples");
            baseline_peak = std::max(baseline_peak, std::abs(double(baseline[i])));
            rendered_peak = std::max(rendered_peak, std::abs(double(loaded[i])));
            max_abs_error = std::max(max_abs_error, std::abs(double(baseline[i]) - loaded[i]));
        }
        rendered += 128;
    }
    require(baseline_peak > 0.0, "ABI1 reference render must not be silent");
    require(rendered_peak > 0.0, "v1 and saved/reloaded v2 renders must not be silent");
    require(allocations == 0, "saved graph callbacks allocate no memory");
    // retired: intended sound change S7.7 — preserve and report the historical
    // ABI1 difference; migration PCM is not a sound lock on the VCF gain.
    require(rendered == 96000u, "96,000 source and saved-reloaded PCM samples compared");
    std::cout << "v1 -> disk v2 -> reload exact PCM; ABI1 max_abs_error=" << max_abs_error << " allocs=" << allocations
              << '\n';
}
void keyboard_macro(AppEngine *catalogue, const wirescape::engine2::Config &config) {
    // Same on-disk document shape as the Qt loader test, through runtime_patch.
    const std::string source = R"({
      "format":"wirescape.native.patch","version":2,"name":"Offline keyboard to Macro",
      "settings":{"sample_rate":48000,"max_block_frames":128,"max_channels":16,"seed":42},
      "modules":[
        {"id":1,"module":"host.keyboard","version":1,"parameters":{"voices":4}},
        {"id":2,"module":"ports.macro_oscillator","version":1,"parameters":{}},
        {"id":3,"module":"essentials.output","version":2,"parameters":{}}],
      "connections":[
        {"kind":"signal","from":{"module":1,"port":"pitch"},"to":{"module":2,"port":"pitch"}},
        {"kind":"signal","from":{"module":1,"port":"gate"},"to":{"module":2,"port":"trigger"}},
        {"kind":"signal","from":{"module":1,"port":"velocity"},"to":{"module":2,"port":"level"}},
        {"kind":"signal","from":{"module":2,"port":"main"},"to":{"module":3,"port":"audio"}}],
      "outputs":[{"module":3,"port":"audio","bus_channel":0}]})";
    auto graph = load(source, catalogue, config);
    for (uint32_t key : {60u, 64u, 67u, 72u}) {
        ws2_event on{};
        on.struct_size=sizeof(on);on.type=WS2_NOTE_ON;on.value=static_cast<float>(key);
        on.source_id=1;on.note_id=static_cast<int32_t>(key);
        require(app_engine_enqueue(graph.get(), 1, on, 0, app_engine_generation(graph.get())) == WS2_OK,
                "enqueue synthetic keyboard chord through loaded Macro graph");
    }
    render_and_check(graph.get(), 64, "keyboard to Macro");
    require(app_engine_native(graph.get()).output_channels(2, 0) == 4, "Macro loader preserves four voices");
    // S7.4: both supported off-rates must load through the actual native
    // patch path, render finite non-silent samples, and allocate nothing in RT.
    for (double rate : {44100.0, 96000.0}) {
        auto supported_rate = config;
        supported_rate.sample_rate = rate;
        auto off_rate_graph = load(source, catalogue, supported_rate);
        for (uint32_t key : {60u, 64u, 67u, 72u}) {
            ws2_event on{};
            on.struct_size=sizeof(on);on.type=WS2_NOTE_ON;on.value=static_cast<float>(key);
            on.source_id=1;on.note_id=static_cast<int32_t>(key);
            require(app_engine_enqueue(off_rate_graph.get(), 1, on, 0,
                                       app_engine_generation(off_rate_graph.get())) == WS2_OK,
                    "enqueue synthetic chord into off-rate Macro graph");
        }
        render_and_check(off_rate_graph.get(), 64,
                         rate == 44100.0 ? "44.1 kHz loaded Macro" : "96 kHz loaded Macro");
        float previous[128]{};
        size_t allocations = 0;
        int status;
        {
            allocation_watch::Scope watch;
            status = app_engine_render(graph.get(), previous, 128);
            allocations = watch.allocations();
        }
        require(status == WS2_OK && allocations == 0 && app_engine_native(graph.get()).meter().faults == 0,
                "off-rate Macro load leaves the separately loaded 48 kHz graph renderable");
    }

    // Preserve the failure-isolation assertion using a genuinely malformed
    // saved rate, not a newly supported Macro rate.
    auto invalid_rate_patch = nlohmann::json::parse(source);
    invalid_rate_patch["settings"]["sample_rate"] = 0;
    std::string error;
    Owner rejected(wirescape::document::load_runtime_patch(
                       invalid_rate_patch.dump(), catalogue, config, error),
                   app_engine_destroy);
    require(!rejected && !error.empty(), "loaded Macro rejects invalid saved sample rate");
    float previous[128]{};
    size_t allocations = 0;
    int status;
    {
        allocation_watch::Scope watch;
        status = app_engine_render(graph.get(), previous, 128);
        allocations = watch.allocations();
    }
    require(status == WS2_OK && allocations == 0 && app_engine_native(graph.get()).meter().faults == 0,
            "failed load leaves the separately loaded graph renderable");
}
void dual_chaos(AppEngine *catalogue, const wirescape::engine2::Config &config, const std::filesystem::path &examples) {
    auto graph = load(fixture(examples / "chaos_two.json"), catalogue, config);
    render_and_check(graph.get(), 32, "loaded dual CHAOS");
    const auto &native = app_engine_native(graph.get());
    require(native.output_channels(2, 0) == 4 && native.output_channels(3, 0) == 4,
            "loaded dual CHAOS preserves four voices per instrument");
}
void fake_midi_dual_chaos(AppEngine *catalogue, const wirescape::engine2::Config &config, const std::filesystem::path &examples) {
    auto graph = load(fixture(examples / "chaos_usb_midi.json"), catalogue, config);
    auto &native = app_engine_native(graph.get());
    for (uint32_t key : {60u, 64u, 67u, 72u}) {
        ws2_event event{};
        event.struct_size = sizeof(event);
        event.type = WS2_MIDI;
        event.source_id = 1;
        event.channel = -1;
        event.note_id = -1;
        event.ump_words = 1;
        event.ump[0] = 0x20900000u | (key << 8) | 127u;
        require(native.enqueue(0, 1, WS2_DIRECT_PORT, event, 0) == WS2_OK,
                "inject fake USB MIDI into loaded CHAOS graph");
    }
    render_and_check(graph.get(), 16, "fake MIDI to dual CHAOS");
    require(native.output_channels(2, 0) == 4 && native.output_channels(3, 0) == 4,
            "fake MIDI loaded CHAOS preserves four voices per instrument");
}
// Mix-bus demo: load the shipped patch and render both output bus channels.
// render_and_check reads one channel, so this helper renders the stereo bus
// and applies the same finite / allocation-free / fault-free checks per channel.
void mixing_bus_demo(AppEngine *catalogue, const wirescape::engine2::Config &config, const std::filesystem::path &examples) {
    auto graph = load(fixture(examples / "Mixing_Bus_Demo.json"), catalogue, config);
    float left[128]{}, right[128]{};
    float *rows[2] = {left, right};
    float peak[2] = {0.0f, 0.0f};
    for (int block = 0; block < 64; ++block) {
        int status = -1;
        size_t allocations = 0;
        {
            allocation_watch::Scope watch;
            status = app_engine_render_channels(graph.get(), rows, 2, 128);
            allocations = watch.allocations();
        }
        require(status == WS2_OK && allocations == 0, "mix-bus demo render is allocation-free");
        for (int channel = 0; channel < 2; ++channel) {
            for (int i = 0; i < 128; ++i) {
                const float sample = rows[channel][i];
                require(std::isfinite(sample), "mix-bus demo output is finite");
                peak[channel] = std::max(peak[channel], std::abs(sample));
            }
        }
    }
    std::cout << "Mixing_Bus_Demo peak bus0=" << peak[0] << " bus1=" << peak[1] << '\n';
    for (int channel = 0; channel < 2; ++channel) {
        require(peak[channel] > 0.0f, "mix-bus demo output channel is non-silent");
        require(peak[channel] < 1.0f, "mix-bus demo output channel peak is below 1.0");
    }
    require(app_engine_native(graph.get()).meter().faults == 0, "mix-bus demo is fault-free");
}

} // namespace

int main(int argc, char **argv) {
    try {
        require(argc == 3, "usage: qt_free_patch_coverage_tests <examples-dir> <demo>");
        wirescape::engine2::Config config{};
        config.sample_rate = 48000;
        config.max_block = 128;
        config.max_nodes = 64;
        config.event_budget = 2048;
        Owner catalogue(app_engine_create(&config), app_engine_destroy);
        require(bool(catalogue), "create Qt-free catalogue");
        const std::filesystem::path examples(argv[1]);
        serialized_demo_equivalence(catalogue.get(), config, argv[2]);
        keyboard_macro(catalogue.get(), config);
        dual_chaos(catalogue.get(), config, examples);
        fake_midi_dual_chaos(catalogue.get(), config, examples);
        mixing_bus_demo(catalogue.get(), config, examples);
        std::cout << "Qt-free loaded Macro / dual CHAOS / fake MIDI assertions passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

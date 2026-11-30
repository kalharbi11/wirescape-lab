// SPDX-License-Identifier: GPL-3.0-only
// Standalone generated-header compilation and validation; not wired to runtime.
#include "host/sidecar/generated/protocol_v0.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

int main() {
    using Json = nlohmann::json;
    using wirescape::protocol_v0::validate;

    Json patch = {
        {"format", "wirescape.native.patch"}, {"version", 2},
        {"modules", Json::array({{{"id", 7}, {"module", "essentials.output"},
                                   {"future_module", {{"opaque", Json::array({1, 2, 3})}}}}})},
        {"connections", Json::array()},
        {"future_document", {{"revision", 10}, {"blob", "retained"}}}
    };
    const Json before = patch;
    Json good = {{"v", 0}, {"id", "r2"}, {"type", "loadGraph"}, {"patch", patch}};
    assert(validate(good));
    assert(good["patch"] == before);
    good["patch"]["modules"][0]["id"] = 0;
    assert(!validate(good));

    assert(validate(Json{{"v", 0}, {"id", "test"}, {"type", "panic"}}));
    assert(!validate(Json{{"v", 0}, {"id", "test"}, {"type", "not-a-command"}}));
    assert(validate(Json{{"v", 0}, {"re", "r2"}, {"ok", true}, {"gen", "1"},
                         {"session", "s1"}}));
    assert(!validate(Json{{"v", 0}, {"re", "r2"}, {"ok", false}, {"gen", "1"},
                          {"session", "s1"}}));
    // JSON const/enum semantics: Boolean and Number are disjoint kinds.
    assert(!validate(Json{{"v", false}, {"id", "x"}, {"type", "panic"}}));
    assert(!validate(Json{{"v", 0}, {"re", "x"}, {"ok", 1}, {"gen", "0"}}));
    assert(validate(Json{{"v", 0}, {"re", "x"}, {"ok", true}, {"gen", "0"}}));
    assert(!validate(Json{{"v", 0}, {"id", "x"}, {"type", "noteOn"}}));

    // Single source of truth for Python/TS/C++ and real sidecar Q8 verdicts.
    std::ifstream source("tools/protocol/request_id_cases.json");
    assert(source.good());
    Json cases = Json::parse(source);
    assert(cases.is_array() && cases.size() >= 10);
    for (const auto &item : cases) {
        const Json command = {{"v", 0}, {"id", item.at("id")}, {"type", "panic"}};
        const bool expected = item.at("valid").get<bool>();
        if (validate(command) != expected) {
            std::cerr << "Q8 C++ request ID mismatch: " << item.at("name") << "\\n";
            return 1;
        }
    }
    // Q13 shared bus_channel boundaries. 63 was the old PV1 schema limit,
    // not a runtime/document/spec limit (native runtime accepts 0..15).
    std::ifstream bus_source("tools/protocol/bus_channel_cases.json");
    assert(bus_source.good());
    Json bus_cases = Json::parse(bus_source);
    assert(bus_cases.is_array() && bus_cases.size() == 6);
    for (const auto &item : bus_cases) {
        Json routed = patch;
        routed["outputs"] = Json::array({{{"module", 7}, {"port", "audio"},
                                          {"bus_channel", item.at("value")}}});
        for (const auto &method : {"loadGraph", "applyGraph"}) {
            const Json wire = {{"v", 0}, {"id", "bus"}, {"type", method}, {"patch", routed}};
            const bool expected = item.at("valid").get<bool>();
            if (validate(wire) != expected) {
                std::cerr << "Q13 C++ bus_channel mismatch: " << item.at("name")
                          << "/" << method << "\n";
                return 1;
            }
        }
    }
    // Q-5 (A173): additionalProperties types telemetry.readouts values as numbers.
    std::ifstream readouts_source("tools/protocol/readouts_cases.json");
    assert(readouts_source.good());
    Json readouts_cases = Json::parse(readouts_source);
    assert(readouts_cases.is_array() && readouts_cases.size() >= 8);
    for (const auto &item : readouts_cases) {
        const Json wire = {{"v", 0}, {"session", "s1"}, {"type", "telemetry"}, {"gen", "4"},
                           {"telemetry", {{"tick", 1}, {"readouts", item.at("readouts")}}}};
        if (validate(wire) != item.at("valid").get<bool>()) {
            std::cerr << "Q-5 C++ readouts mismatch: " << item.at("name") << "\n";
            return 1;
        }
    }
    const Json apply_result = {{"path", "live"}, {"replaced", Json::array()},
                               {"unapplied", Json::array()}};
    const auto &result_shape = wirescape::protocol_v0::schema()["$defs"]["applyGraphResult"];
    assert(wirescape::protocol_v0::matches(result_shape, apply_result));
    assert(!wirescape::protocol_v0::matches(
        result_shape, Json{{"path", "unknown"}, {"replaced", Json::array()},
                           {"unapplied", Json::array()}}));
    assert(validate(Json{{"v", 0}, {"re", "apply"}, {"ok", true}, {"gen", "1"},
                         {"result", apply_result}}));
    assert(!validate(Json{{"v", 0}, {"re", "apply"}, {"ok", true}, {"gen", "1"},
                          {"result", Json{{"path", "unknown"}}}}));

    // Generic non-request-ID strings retain Unicode-codepoint semantics.
    for (const std::string& scalar : {std::string(u8"é"), std::string(u8"🙂")}) {
        std::string device;
        for (int i = 0; i < 129; ++i) device += scalar;
        assert(device.size() > 256);
        assert(validate(Json{{"v", 0}, {"id", "ascii"},
                             {"type", "selectAudioDevice"}, {"deviceId", device}}));
        for (int i = 129; i < 257; ++i) device += scalar;
        assert(!validate(Json{{"v", 0}, {"id", "ascii"},
                              {"type", "selectAudioDevice"}, {"deviceId", device}}));
    }

    std::cout << "unwired generated C++ protocol v0 validator passed\n";
}

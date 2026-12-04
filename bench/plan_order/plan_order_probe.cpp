// SPDX-License-Identifier: GPL-3.0-only
// S1 (0013 section 8): prints the component execution order the engine settled on for one patch.
// Bench-only: built against the Release libs; changes no engine file. It includes engine/impl.h
// read-only and reads Engine::p_ (private by class default) through a bench-local, macro-free
// explicit-instantiation accessor: access checks do not apply to the template arguments of an
// explicit instantiation ([temp.spec]), so &Engine::p_ may be named there and handed out by a
// hidden friend. Engine::Impl is never named; its fields are public.
// Usage: plan_order_probe PATCH.json   -> one JSON line on stdout.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "../../engine/engine2.h"
#include "../../engine/control/app_engine.h"
#include "../../host/document/runtime_patch.h"
#include "../../engine/impl.h"

using Json = nlohmann::json;
namespace {
struct EngineImplTag {
    friend auto engine_impl_member(EngineImplTag);  // hidden friend; defined by the instantiation below
};
template <auto Member>
struct EngineImplAccess {
    friend auto engine_impl_member(EngineImplTag) { return Member; }
};
template struct EngineImplAccess<&wirescape::engine2::Engine::p_>;

std::string quoted(const std::string& s) {
    Json j = s;
    return j.dump();
}
}
int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: plan_order_probe PATCH.json\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string bytes = buffer.str();
    wirescape::engine2::Config cfg{};
    cfg.sample_rate = 48000;
    cfg.max_block = 128;
    cfg.max_nodes = 256;
    cfg.event_budget = 2048;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> catalog(app_engine_create(&cfg), app_engine_destroy);
    std::string error;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> engine(
        wirescape::document::load_runtime_patch(bytes, catalog.get(), cfg, error), app_engine_destroy);
    if (!engine) {
        std::printf("{\"status\":\"refused\",\"error\":%s}\n", ::quoted(error).c_str());
        return 0;
    }
    auto& native = app_engine_native(engine.get());
    const auto& impl = native.*engine_impl_member(EngineImplTag{});
    const auto* layout = impl->render_layout ? impl->render_layout : impl->layout.get();
    std::printf("{\"status\":\"ok\",\"order\":[");
    bool first = true;
    for (const auto& component : layout->components)
        for (const auto* node : component.nodes) {
            std::printf("%s%u", first ? "" : ",", node->instance.id);
            first = false;
        }
    std::printf("],\"components\":[");
    for (size_t i = 0; i < layout->components.size(); ++i) {
        std::printf("%s%zu", i ? "," : "", layout->components[i].nodes.size());
    }
    std::printf("]}\n");
    return 0;
}

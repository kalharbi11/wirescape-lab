// SPDX-License-Identifier: GPL-3.0-only
// Offline, device-free CPU probe for one built-in module: N instances, a saw into the first
// signal input, seeded noise into the second, parameters at their defaults unless --param sets
// them (--param id=value, repeatable) and --alternate id=a:b:K flips one between two values every
// K blocks (forces mode crossfades, band-layout changes and so on). Prints one line:
//   module_cpu_probe {"module":..., "render_ns":{"max":..,"p99":..}, "allocations":.., ...}
#include "../../tests/native/abi2/allocation_watch.h"
#include "../data_slots.h"
#include "module_registry.h"
#include "module_cpu_probe_output.h"
#include "runtime_module_config.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

// Optional client requests: no Valgrind dependency for ordinary native builds.
#if defined(__linux__) && __has_include(<valgrind/callgrind.h>)
#include <valgrind/callgrind.h>
#endif

namespace {
struct Arena {
    std::vector<unsigned char> bytes;
    size_t used = 0;
    // Fixed ws2_host allocator signature; size/alignment order is defined by the ABI.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    static void *WS2_CALL alloc(void *context, size_t size, size_t alignment, uint32_t) {
        auto &a = *static_cast<Arena *>(context);
        const uintptr_t base = reinterpret_cast<uintptr_t>(a.bytes.data());
        const uintptr_t next = (base + a.used + alignment - 1) & ~(uintptr_t(alignment) - 1);
        if (next - base + size > a.bytes.size()) return nullptr;
        a.used = next - base + size;
        return a.bytes.data() + (next - base);
    }
};

struct Instance {
    const ws2_descriptor *d = nullptr;
    Arena arena;
    ws2_host host{sizeof(ws2_host), &arena, Arena::alloc};
    void *self = nullptr;
    std::vector<uint8_t> config_bytes; // per-instance native configuration (lab #718)
    ws2_config config{};
    std::vector<std::vector<float>> out_store;
    std::vector<std::vector<float *>> out_rows;
    std::vector<ws2_signal_out> outputs;
    std::vector<const float *> in_rows;
    std::vector<ws2_signal> inputs;
    std::vector<float> values;
    std::vector<const float *> value_rows;
    std::vector<ws2_signal> params;
    std::vector<ws2_event_list> event_inputs;
    std::vector<ws2_event> direct_notes;             // --notes: delivered on ctx.events in block 0
    std::vector<std::vector<ws2_event>> port_notes;  // --notes: the same, per WS2_EVENT input port
    // Descriptor-default data slots, packed off the timed path exactly as the
    // engine does at build (initialize_data_slots); views stay stable for process.
    wirescape::engine2::InstanceData data;
    ws2_process ctx{};
};

int fail(const char *message) {
    std::fprintf(stderr, "module_cpu_probe: %s\n", message);
    return 2;
}
} // namespace

int main(int argc, char **argv) {
    std::string id;
    uint32_t instances = 2, block = 128, channels = 1;
    double rate = 48000, seconds = 60;
    uint64_t seed = 42;
    std::string notes_mode;
    std::vector<int32_t> note_keys;
    bool denormal_input = false;
    std::vector<std::pair<std::string, float>> settings;
    std::string alternate_id, settings_text;
    float alternate_a = 0, alternate_b = 0;
    uint32_t alternate_every = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string key = argv[i], value = argv[i + 1];
        if (key == "--module") id = value;
        else if (key == "--input-mode") {
            if (value == "normal") denormal_input = false;
            else if (value == "denormal") denormal_input = true;
            else return fail("--input-mode must be normal or denormal");
        }
        else if (key == "--notes") {
            if (value == "held") note_keys = {60};
            else if (value == "chord") note_keys = {60, 64, 67};
            else return fail("--notes must be held or chord");
            notes_mode = value;
        }
        else if (key == "--instances") instances = uint32_t(std::stoul(value));
        else if (key == "--rate") rate = std::stod(value);
        else if (key == "--block") block = uint32_t(std::stoul(value));
        else if (key == "--channels") {
            const unsigned long count = std::stoul(value);
            if (count < 1 || count > 16) return fail("--channels must be in 1..16");
            channels = static_cast<uint32_t>(count);
        } else if (key == "--seconds") seconds = std::stod(value);
        else if (key == "--seed") seed = std::stoull(value);
        else if (key == "--param") {
            const size_t eq = value.find('=');
            if (eq == std::string::npos || !eq) return fail("--param needs id=value");
            settings.emplace_back(value.substr(0, eq), std::stof(value.substr(eq + 1)));
            settings_text += (settings_text.empty() ? "" : ",") + value;
        } else if (key == "--alternate") {
            const size_t eq = value.find('='), c1 = value.find(':', eq), c2 = value.find(':', c1 + 1);
            if (eq == std::string::npos || !eq || c1 == std::string::npos || c2 == std::string::npos)
                return fail("--alternate needs id=a:b:blocks");
            alternate_id = value.substr(0, eq);
            alternate_a = std::stof(value.substr(eq + 1, c1 - eq - 1));
            alternate_b = std::stof(value.substr(c1 + 1, c2 - c1 - 1));
            alternate_every = uint32_t(std::stoul(value.substr(c2 + 1)));
            if (!alternate_every) return fail("--alternate needs blocks >= 1");
        } else return fail("unknown argument");
    }
    if (id.empty() || !instances || instances > 16 || !block || block > 4096 || !(rate >= 8000) || !(seconds > 0))
        return fail("usage: --module ID [--instances N] [--rate HZ] [--block FRAMES] "
                                "[--seconds S] [--seed N] [--channels 1..16] [--notes held|chord]");
    const ws2_descriptor *d = nullptr;
    for (const ws2_descriptor *m : wirescape::app::builtin_modules())
        if (id == m->id) d = m;
    if (!d) return fail("module is not a built-in");
    auto param_index = [&](const std::string &name) -> int {
        for (uint32_t p = 0; p < d->param_count; ++p)
            if (name == d->params[p].id) return int(p);
        return -1;
    };
    for (const auto &[name, value] : settings)
        if (param_index(name) < 0) return fail("--param names an unknown parameter");
    const int alternate = alternate_id.empty() ? -1 : param_index(alternate_id);
    if (!alternate_id.empty() && alternate < 0) return fail("--alternate names an unknown parameter");

    constexpr uint32_t capacity = 16;
    std::vector<std::unique_ptr<Instance>> all;
    const size_t frames_total = size_t(seconds * rate);
    std::vector<float> saw(block), noise(block), zero(block, 0.f);
    for (uint32_t n = 0; n < instances; ++n) {
        auto x = std::make_unique<Instance>();
        x->d = d;
        // The production adapter's bytes for an empty patch config, with the graph instance
        // number n + 1 (Chord needs a distinct 4-byte tag per instance). Modules whose empty
        // config is rejected keep the previous null configuration.
        try {
            x->config_bytes = wirescape::document::runtime_module_config(d->id, nlohmann::json::object(), n + 1);
        } catch (const std::exception &) {
            x->config_bytes.clear();
        }
        x->config = {sizeof(ws2_config), rate, block, capacity, seed,
                     x->config_bytes.empty() ? nullptr : x->config_bytes.data(), uint32_t(x->config_bytes.size())};
        ws2_memory memory{sizeof(ws2_memory), 0, 0, 0, 0, 0};
        if (d->memory_requirements(&x->config, &memory) != WS2_OK) return fail("memory_requirements failed");
        x->arena.bytes.resize(memory.fast_bytes + memory.large_bytes + (1u << 20));
        x->self = d->create(&x->host);
        if (!x->self) return fail("create/prepare failed");
        // 0031 / A169: lend prepare scratch the way engine/build.cpp does, outside the timed and
        // allocation-watched regions, and free it when prepare returns.
        {
            const size_t scratch_alignment =
                std::max(size_t(memory.scratch_alignment ? memory.scratch_alignment : 32), size_t(32));
            void *scratch = nullptr;
            if (memory.scratch_bytes) {
                scratch = ::operator new(memory.scratch_bytes, std::align_val_t(scratch_alignment), std::nothrow);
                if (!scratch) return fail("scratch allocation failed");
                x->config.scratch = scratch;
                x->config.scratch_bytes = memory.scratch_bytes;
            }
            const bool prepared = d->prepare(x->self, &x->config, &x->host) == WS2_OK;
            if (scratch) ::operator delete(scratch, std::align_val_t(scratch_alignment));
            x->config.scratch = nullptr;
            x->config.scratch_bytes = 0;
            if (!prepared) return fail("create/prepare failed");
        }
        std::string data_error;
        if (!wirescape::engine2::initialize_data_slots(*d, x->data, data_error)) return fail("data slot initialization failed");
        x->out_store.assign(size_t(d->output_count) * capacity, std::vector<float>(block));
        x->out_rows.resize(d->output_count);
        for (uint32_t o = 0; o < d->output_count; ++o) {
            for (uint32_t c = 0; c < capacity; ++c)
                x->out_rows[o].push_back(x->out_store[size_t(o) * capacity + c].data());
            x->outputs.push_back({sizeof(ws2_signal_out), x->out_rows[o].data(), 1, 0, capacity});
        }
        x->in_rows.resize(d->input_count);
        for (uint32_t p = 0; p < d->input_count; ++p) {
            x->in_rows[p] = p == 0 ? saw.data() : p == 1 ? noise.data() : zero.data();
            x->inputs.push_back({sizeof(ws2_signal), &x->in_rows[p], 1, uint32_t(p < 2 ? WS2_CONNECTED : 0)});
            x->event_inputs.push_back({sizeof(ws2_event_list), 0, nullptr});
        }
        x->values.resize(d->param_count);
        x->value_rows.resize(d->param_count);
        for (uint32_t p = 0; p < d->param_count; ++p) {
            x->values[p] = d->params[p].initial;
            for (const auto &[name, value] : settings)
                if (name == d->params[p].id) x->values[p] = value;
            x->value_rows[p] = &x->values[p];
            x->params.push_back({sizeof(ws2_signal), &x->value_rows[p], 1, WS2_CONSTANT});
        }
        auto &c = x->ctx;
        c.struct_size = sizeof(c);
        c.frames = block;
        c.sample_rate = rate;
        c.channels = channels;
        c.input_count = d->input_count;
        c.output_count = d->output_count;
        c.param_count = d->param_count;
        c.inputs = x->inputs.data();
        c.outputs = x->outputs.data();
        c.params = x->params.data();
        c.event_inputs = x->event_inputs.data();
        c.events = {sizeof(ws2_event_list), 0, nullptr};
        if (!note_keys.empty()) {
            // The renderer's shape (engine/render.cpp gather_events): each event goes to ctx.events and to
            // the list of the port it targets. Notes are never released, so they are held for the whole run.
            x->port_notes.resize(d->input_count);
            int32_t id = 0;
            for (const int32_t key : note_keys) {
                ws2_event e{};
                e.struct_size = sizeof(e);
                e.type = WS2_NOTE_ON;
                e.offset = 0;
                e.note_id = id++;
                e.channel = 0;
                e.key = key;
                e.value = .8f;
                e.port = WS2_DIRECT_PORT;
                x->direct_notes.push_back(e);
                for (uint32_t p = 0; p < d->input_count; ++p) {
                    if (d->inputs[p].kind != WS2_EVENT) continue;
                    e.port = p;
                    x->port_notes[p].push_back(e);
                }
            }
        }
        c.data_count = uint32_t(x->data.view.size());
        c.data = x->data.view.empty() ? nullptr : x->data.view.data();
        all.push_back(std::move(x));
    }

    const size_t blocks = frames_total / block;
    std::vector<int64_t> ns(blocks);
    double phase = 0;
    module_cpu_probe::OutputEvidence output_evidence;
    uint32_t lcg = uint32_t(seed) * 2654435761u + 1u;
    size_t allocations = 0, faults = 0;
    // --notes: block 0 is peeled out of the main loop so the loop itself carries no per-block note work and a
    // run without the flag executes exactly the loop it did before. This body is the loop body with the note
    // lists set before the timed scope and cleared after it; keep the two in step.
    size_t first_block = 0;
    if (!note_keys.empty() && blocks > 0) {
        const size_t k = 0;
        for (uint32_t i = 0; i < block; ++i) { // inputs are prepared outside the timed region
            phase += 110.0 / rate;
            if (phase >= 1) phase -= 1;
            saw[i] = denormal_input ? 1e-30f : float(phase - .5);
            lcg = lcg * 1664525u + 1013904223u;
            noise[i] = denormal_input ? 1e-30f : .3f * (float(lcg >> 8) / 8388608.f - 1.f);
        }
        if (alternate >= 0)
            for (auto &x : all) x->values[size_t(alternate)] = (k / alternate_every) % 2 ? alternate_b : alternate_a;
        for (auto &x : all) { // prepared outside the timed region, delivered once
            x->ctx.events = {sizeof(ws2_event_list), uint32_t(x->direct_notes.size()), x->direct_notes.data()};
            for (uint32_t p = 0; p < d->input_count; ++p)
                if (d->inputs[p].kind == WS2_EVENT)
                    x->event_inputs[p] = {sizeof(ws2_event_list), uint32_t(x->port_notes[p].size()), x->port_notes[p].data()};
        }
        const auto start = std::chrono::steady_clock::now();
        {
            allocation_watch::Scope watch;
            for (auto &x : all) {
                if (d->process(x->self, &x->ctx) != WS2_OK) ++faults;
                x->ctx.frame_position += block;
            }
            allocations += watch.allocations();
        }
        ns[k] = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
        for (auto &x : all) {
            x->ctx.events = {sizeof(ws2_event_list), 0, nullptr};
            for (auto &list : x->event_inputs) list = {sizeof(ws2_event_list), 0, nullptr};
        }
        for (auto &x : all) {
            for (uint32_t o = 0; o < d->output_count; ++o) output_evidence.scan(x->outputs[o], {block, capacity});
        }
        first_block = 1;
    }
    for (size_t k = first_block; k < blocks; ++k) {
        for (uint32_t i = 0; i < block; ++i) { // inputs are prepared outside the timed region
            phase += 110.0 / rate;
            if (phase >= 1) phase -= 1;
            saw[i] = denormal_input ? 1e-30f : float(phase - .5);
            lcg = lcg * 1664525u + 1013904223u;
            noise[i] = denormal_input ? 1e-30f : .3f * (float(lcg >> 8) / 8388608.f - 1.f);
        }
        if (alternate >= 0)
            for (auto &x : all) x->values[size_t(alternate)] = (k / alternate_every) % 2 ? alternate_b : alternate_a;
        const auto start = std::chrono::steady_clock::now();
        {
            allocation_watch::Scope watch;
            for (auto &x : all) {
                if (d->process(x->self, &x->ctx) != WS2_OK) ++faults;
                x->ctx.frame_position += block;
            }
            allocations += watch.allocations();
        }
        ns[k] = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
        for (auto &x : all) {
            for (uint32_t o = 0; o < d->output_count; ++o) output_evidence.scan(x->outputs[o], {block, capacity});
        }
    }
    for (auto &x : all) d->destroy(x->self);
    // A120: the timing samples are wall-clock dependent. Keep their sorting,
    // formatting and subsequent cleanup outside the whole-probe Ir count.
    // The measured loop, callbacks, scan and teardown above remain unchanged.
    // Collection starts enabled in the gate's standard Callgrind invocation.
    // Toggle only collection, not instrumentation: stopping instrumentation
    // loses the accumulated summary needed by the two-length reader.
#if defined(CALLGRIND_TOGGLE_COLLECT)
    CALLGRIND_TOGGLE_COLLECT;
#endif
    std::vector<int64_t> sorted = ns;
    std::sort(sorted.begin(), sorted.end());
    const int64_t worst = sorted.empty() ? 0 : sorted.back();
    const int64_t p99 = sorted.empty() ? 0 : sorted[std::min(sorted.size() - 1, size_t(double(sorted.size()) * .99))];
    // Only with --notes, so a run without the flag prints exactly what it printed before.
    const std::string notes_json =
        notes_mode.empty() ? std::string()
                           : ",\"notes\":\"" + notes_mode + "\",\"note_count\":" + std::to_string(note_keys.size());
    std::printf("module_cpu_probe {\"module\":\"%s\",\"instances\":%u,\"sample_rate\":%.0f,"
                "\"block\":%u,\"channels\":%u,\"seconds\":%g,"
                "\"input_mode\":\"%s\",\"blocks\":%zu,\"render_ns\":{\"max\":%lld,\"p99\":%lld},\"period_ns\":%.0f,\"allocations\":%zu,"
                "\"faults\":%zu,\"peak\":%.6g,\"params\":\"%s\",\"alternate\":\"%s\"%s}\n",
                id.c_str(), instances, rate, block, channels, seconds, denormal_input ? "denormal" : "normal", blocks, (long long)worst, (long long)p99,
                1e9 * block / rate, allocations, faults + output_evidence.faults, output_evidence.peak,
                settings_text.c_str(),
                alternate_id.empty() ? ""
                                     : (alternate_id + "=" + std::to_string(alternate_a) + ":" +
                                        std::to_string(alternate_b) + ":" + std::to_string(alternate_every))
                                           .c_str(),
                notes_json.c_str());
    return 0;
}

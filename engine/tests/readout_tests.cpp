// SPDX-License-Identifier: GPL-3.0-only
// M8-1b J2 (0029 section 4, A166 9): module readouts reach telemetry taps.
#include "../../tests/native/abi2/allocation_watch.h"
#include "engine2.h"
#include "wirescape_sdk.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
using namespace wirescape::engine2;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"readout check line %d: %s\n",__LINE__,#x);std::abort();}}while(0)

namespace {
std::atomic<bool> writing{true};
std::atomic<uint32_t> seen_count{UINT32_MAX};
std::atomic<uintptr_t> seen_pointer{1};

struct Probe {
    static constexpr ws::Info info{"test.readout_probe", "Readout probe", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_CV_BI)};
    static constexpr std::array<ws2_param, 0> params{};
    static constexpr std::array readouts{ws::readout("value", "Value", -1e9f, 1e9f),
                                         ws::readout("negated", "Negated", -1e9f, 1e9f),
                                         ws::readout("idle", "Idle", 0, 1, "", 3, 0)};
    uint32_t block = 0;
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        b.out(0).set_channels(1);
        b.out(0).mark_constant(true);
        b.out(0).ch(0)[0] = 0;
        if (!writing.load(std::memory_order_relaxed)) return;
        const float v = static_cast<float>(++block);
        auto r = b.readouts();
        r.set(0, v);
        r.set(1, -v); // A torn copy would show a pair that does not cancel.
    }
};
struct Plain {
    static constexpr ws::Info info{"test.readout_none", "No readouts", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_CV_BI)};
    static constexpr std::array<ws2_param, 0> params{};
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        b.out(0).set_channels(1);
        b.out(0).mark_constant(true);
        b.out(0).ch(0)[0] = .5f;
    }
};
int WS2_CALL plain_probe(void *self, ws2_process *p) {
    seen_count.store(p->readout_count, std::memory_order_relaxed);
    seen_pointer.store(reinterpret_cast<uintptr_t>(p->readouts), std::memory_order_relaxed);
    return ws::Module<Plain>::descriptor()->process(self, p);
}
int WS2_CALL probe_alignment(void *self, ws2_process *p) {
    seen_count.store(p->readout_count, std::memory_order_relaxed);
    seen_pointer.store(reinterpret_cast<uintptr_t>(p->readouts), std::memory_order_relaxed);
    return ws::Module<Probe>::descriptor()->process(self, p);
}
Tap readout(uint32_t node, uint32_t slot) { return Tap{Tap::Readout, node, slot, Tap::First}; }
void render(Engine &e, uint32_t frames = 16) {
    std::array<float, 4096> a{}, b{};
    float *out[] = {a.data(), b.data()};
    CHECK(e.render(out, 2, frames) == WS2_OK);
}
Config config() {
    Config c;
    c.max_block = 4096;
    c.ring_capacity = 256;
    c.future_capacity = 1024;
    return c;
}

void descriptor_validation() {
    const ws2_descriptor base = *ws::Module<Probe>::descriptor();
    CHECK(base.readout_count == 3);
    { Engine e; CHECK(e.add_node(1, &base)); }

    std::array<ws2_readout, 9> nine{};
    const char *ids[] = {"a", "b", "c", "d", "e", "f", "g", "h", "i"};
    for (size_t i = 0; i < nine.size(); ++i) nine[i] = ws::readout(ids[i], ids[i], 0, 1);
    auto over = base;
    over.readout_count = 9;
    over.readouts = nine.data();
    { Engine e; CHECK(!e.add_node(1, &over)); }
    over.readout_count = 8; // The cap itself is allowed.
    { Engine e; CHECK(e.add_node(1, &over)); }

    const std::array<ws2_readout, 2> duplicate{ws::readout("x", "X", 0, 1), ws::readout("x", "Y", 0, 1)};
    auto dup = base;
    dup.readout_count = 2;
    dup.readouts = duplicate.data();
    { Engine e; CHECK(!e.add_node(1, &dup)); }

    const std::array<ws2_readout, 1> empty{ws::readout("", "Empty", 0, 1)};
    auto blank = base;
    blank.readout_count = 1;
    blank.readouts = empty.data();
    { Engine e; CHECK(!e.add_node(1, &blank)); }
    std::array<ws2_readout, 1> missing{ws::readout("ok", "Ok", 0, 1)};
    missing[0].id = nullptr;
    blank.readouts = missing.data();
    { Engine e; CHECK(!e.add_node(1, &blank)); }
    missing[0] = ws::readout("ok", "Ok", 0, 1);
    missing[0].struct_size = 4;
    { Engine e; CHECK(!e.add_node(1, &blank)); }

    auto null_table = base;
    null_table.readouts = nullptr;
    { Engine e; CHECK(!e.add_node(1, &null_table)); }
    null_table.readout_count = 0; // None declared: a null table is the normal shape.
    { Engine e; CHECK(e.add_node(1, &null_table)); CHECK(!e.set_telemetry_taps({readout(1, 0)})); }

    // A166 9.2: a descriptor that ends before the readout fields is read as before;
    // poisoned bytes past its struct_size are never read.
    auto legacy = base;
    legacy.struct_size = offsetof(ws2_descriptor, readout_count);
    legacy.readout_count = 99;
    legacy.readouts = nullptr;
    legacy.process = plain_probe;
    Engine old;
    CHECK(old.add_node(1, &legacy));
    CHECK(!old.set_telemetry_taps({readout(1, 0)}));
    CHECK(old.output(1, 0, 0));
    CHECK(old.prepare());
    render(old);
    CHECK(seen_count.load() == 0 && seen_pointer.load() == 0);

    // A module with none is unchanged: count 0 and a null pointer.
    seen_count = UINT32_MAX;
    seen_pointer = 1;
    auto none = *ws::Module<Plain>::descriptor();
    CHECK(none.readout_count == 0 && none.readouts == nullptr);
    none.process = plain_probe;
    Engine plain;
    CHECK(plain.add_node(1, &none));
    CHECK(plain.output(1, 0, 0));
    CHECK(plain.prepare());
    render(plain);
    CHECK(seen_count.load() == 0 && seen_pointer.load() == 0);
    CHECK(plain.output_sample(1, 0, 0, 0) == .5f);

    // A declaring module gets its own 16-byte-aligned slots.
    auto aligned = base;
    aligned.process = probe_alignment;
    Engine e;
    CHECK(e.add_node(1, &aligned));
    CHECK(!e.set_telemetry_taps({readout(1, 3)}));
    CHECK(e.set_telemetry_taps({readout(1, 0)}));
    CHECK(e.prepare());
    render(e);
    CHECK(seen_count.load() == 3 && seen_pointer.load() && seen_pointer.load() % 16 == 0);
}

void zero_allocations() {
    writing = true;
    Engine e(config());
    CHECK(e.add_node(1, ws::Module<Probe>::descriptor()));
    CHECK(e.add_node(2, ws::Module<Plain>::descriptor()));
    CHECK(e.set_telemetry_taps({readout(1, 0), readout(1, 1), readout(1, 2)}));
    CHECK(e.prepare());
    float values[3]{};
    uint32_t counts[3]{};
    uint64_t frame = 0;
    {
        allocation_watch::Scope watch;
        for (int i = 0; i < 8; ++i) render(e, 17);
        CHECK(e.read_telemetry(values, counts, 3, frame) == 3);
        CHECK(watch.allocations() == 0);
    }
    CHECK(frame == 8 * 17);
    CHECK(values[0] == 8.f && values[1] == -8.f && values[2] == 0.f); // Unwritten slot reads 0.
    CHECK(counts[0] == 0 && counts[1] == 0 && counts[2] == 0);
}

void torn_read() {
    writing = true;
    Engine e(config());
    CHECK(e.add_node(1, ws::Module<Probe>::descriptor()));
    CHECK(e.set_telemetry_taps({readout(1, 0), readout(1, 1)}));
    CHECK(e.prepare());
    std::atomic<bool> stop{false};
    uint64_t observed = 0, mismatched = 0;
    std::thread reader([&] {
        float values[2]{};
        uint32_t counts[2]{};
        uint64_t frame = 0;
        while (!stop.load(std::memory_order_acquire)) {
            CHECK(e.read_telemetry(values, counts, 2, frame) == 2);
            if (!frame) continue; // Bounded contention: unavailable, never torn.
            ++observed;
            if (values[0] != -values[1]) ++mismatched;
        }
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    uint64_t blocks = 0;
    while (std::chrono::steady_clock::now() < deadline || blocks < 20000) {
        render(e, 1);
        ++blocks;
    }
    stop.store(true, std::memory_order_release);
    reader.join();
    std::printf("torn_read: %llu blocks, %llu observations, %llu mismatched\n",
                static_cast<unsigned long long>(blocks), static_cast<unsigned long long>(observed),
                static_cast<unsigned long long>(mismatched));
    CHECK(observed > 0);
    CHECK(mismatched == 0);
}

void survives_edit() {
    writing = true;
    Engine live(config()), candidate(config()), replaced(config());
    CHECK(live.add_node(1, ws::Module<Probe>::descriptor()));
    CHECK(live.set_telemetry_taps({readout(1, 0), readout(1, 1)}));
    CHECK(live.register_producer() == 0);
    CHECK(live.prepare());
    for (int i = 0; i < 5; ++i) render(live);
    float values[4]{};
    uint32_t counts[4]{};
    uint64_t frame = 0;
    CHECK(live.read_telemetry(values, counts, 4, frame) == 2 && frame);
    CHECK(values[0] == 5.f && values[1] == -5.f);

    // The module stops writing; the kept instance must keep its last values.
    writing = false;
    CHECK(candidate.add_node(1, ws::Module<Probe>::descriptor()));
    CHECK(candidate.add_node(2, ws::Module<Probe>::descriptor()));
    CHECK(candidate.set_telemetry_taps({readout(1, 0), readout(1, 1), readout(2, 0)}));
    CHECK(candidate.register_producer() == 0);
    CHECK(candidate.prepare());
    std::atomic<bool> done{false};
    bool accepted = false;
    std::thread control([&] {
        accepted = live.replan(candidate, 200000000);
        done.store(true, std::memory_order_release);
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    do { render(live); std::this_thread::yield(); }
    while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline);
    control.join();
    CHECK(accepted);
    for (int i = 0; i < 4; ++i) render(live);
    CHECK(live.read_telemetry(values, counts, 4, frame) == 3 && frame);
    CHECK(values[0] == 5.f && values[1] == -5.f); // No restart, no reset.
    CHECK(values[2] == 0.f);                       // The new instance starts empty.

    // A replaced instance (new config) is a new instance: its slots start at 0.
    CHECK(replaced.add_node(1, ws::Module<Probe>::descriptor(), {1}));
    CHECK(replaced.set_telemetry_taps({readout(1, 0), readout(1, 1)}));
    CHECK(replaced.register_producer() == 0);
    CHECK(replaced.prepare());
    done = false;
    accepted = false;
    std::thread second([&] {
        accepted = live.replan(replaced, 200000000);
        done.store(true, std::memory_order_release);
    });
    const auto second_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    do { render(live); std::this_thread::yield(); }
    while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < second_deadline);
    second.join();
    CHECK(accepted);
    for (int i = 0; i < 4; ++i) render(live);
    CHECK(live.read_telemetry(values, counts, 4, frame) == 2 && frame);
    CHECK(values[0] == 0.f && values[1] == 0.f);
}
} // namespace

int main() {
    descriptor_validation();
    zero_allocations();
    torn_read();
    survives_edit();
    std::puts("readout tests passed");
    return 0;
}

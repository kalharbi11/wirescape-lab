// SPDX-License-Identifier: GPL-3.0-only
#define emit
#include "dsp.h"
#ifndef emit
static_assert(false, "Chord must restore the caller's Qt keyword macro");
#endif
#undef emit
#include "../../engine/engine2.h"
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../tests/native/abi2/test_modules.h"
#include "../host_keyboard/dsp.h"
#include <algorithm>
#include <array>
#include <memory>

using chord::Chord;
static constexpr uint32_t kFrames = 256;

struct NoteFields {
    int key;
    int32_t id = 0;
    uint32_t source = 1;
    int channel = 0;
    uint32_t offset = 0;
    float velocity = .8f;
};
static ws2_event note(uint32_t type, const NoteFields &n) {
    ws2_event e{};
    e.struct_size = sizeof(e);
    e.type = type;
    e.port = 0;
    e.key = n.key;
    e.note_id = n.id;
    e.source_id = n.source;
    e.channel = n.channel;
    e.offset = n.offset;
    e.value = n.velocity;
    return e;
}
struct Recorder {
    std::array<ws2_event, 512> events{};
    uint32_t count = 0, accepted = 0, limit = 512;
    bool refuse_off = false;
    void clear(uint32_t cap = 512) {
        count = accepted = 0;
        limit = cap;
    }
};
static int WS2_CALL push(void *user, uint32_t port, const ws2_event *e) {
    auto &rec = *static_cast<Recorder *>(user);
    REQUIRE(port == 0 && e->port == 0 && e->struct_size == sizeof(ws2_event));
    if (rec.refuse_off && e->type == WS2_NOTE_OFF) return WS2_CAPACITY;
    if (rec.accepted >= rec.limit) return WS2_CAPACITY;
    REQUIRE(rec.count < rec.events.size());
    rec.events[rec.count++] = *e;
    ++rec.accepted;
    return WS2_OK;
}

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *desc = ws::Module<Chord>::descriptor();
    void *state = nullptr;
    uint8_t instance[4]{};
    struct Buffers {
        float output[16][kFrames]{};
        Recorder recorder{};
    };
    std::unique_ptr<Buffers> storage = std::make_unique<Buffers>();
    Recorder &r = storage->recorder;
    float *rows[16]{};
    ws2_signal_out out[1]{};
    ws2_event_out event_out[1]{};
    ws2_signal input[1]{};
    static constexpr uint32_t kParams = static_cast<uint32_t>(Chord::params.size());
    float values[kParams]{};
    const float *params_data[kParams]{};
    ws2_signal params[kParams]{};
    float readout_slots[4]{};
    ws2_event_list incoming[1]{};
    ws2_process process{};
    Chord *direct = nullptr;

    explicit Rig(uint32_t tag = 1) {
        constexpr double rate = 48000;
        for (int i = 0; i < 4; ++i) instance[i] = uint8_t(tag >> (i * 8));
        const ws2_config cfg{sizeof(cfg), rate, kFrames, 16, 42, instance, sizeof(instance)};
        state = desc->create(&host);
        REQUIRE(state && desc->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t c = 0; c < 16; ++c) rows[c] = storage->output[c];
        out[0] = {sizeof(ws2_signal_out), rows, 0, 0, 16};
        event_out[0] = {sizeof(ws2_event_out), &r, 0, push};
        input[0] = {sizeof(ws2_signal), nullptr, 0, 0};
        for (uint32_t i = 0; i < kParams; ++i) {
            values[i] = Chord::params[i].initial;
            params_data[i] = &values[i];
            params[i] = {sizeof(ws2_signal), &params_data[i], 1, WS2_CONSTANT};
        }
        process.struct_size = sizeof(process);
        process.sample_rate = rate;
        process.channels = 1;
        process.input_count = 1;
        process.output_count = 1;
        process.param_count = kParams;
        process.readout_count = 4;
        process.readouts = readout_slots;
        process.inputs = input;
        process.outputs = out;
        process.params = params;
        process.event_inputs = incoming;
        process.event_outputs = event_out;
    }
    ~Rig() { desc->destroy(state); }

    void run(std::initializer_list<ws2_event> events = {}, uint32_t frames = 128) {
        REQUIRE(frames >= 1 && frames <= kFrames && events.size() <= 32);
        std::array<ws2_event, 32> e{};
        std::copy(events.begin(), events.end(), e.begin());
        incoming[0] = {sizeof(ws2_event_list), uint32_t(events.size()), e.data()};
        process.events = incoming[0];
        process.frames = frames;
        if (direct) {
            ws::Block block(process);
            direct->process(block);
        } else REQUIRE(desc->process(state, &process) == WS2_OK);
        process.frame_position += frames;
    }
};
static void major_and_held_edit() {
    Rig a;
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, 0, 9, 2, 13})});
    REQUIRE(a.r.count == 3);
    const int expected[] = {60, 64, 67};
    int32_t ids[3]{};
    for (int i = 0; i < 3; ++i) {
        const auto &e = a.r.events[i];
        REQUIRE(e.type == WS2_NOTE_ON && e.key == expected[i] && e.offset == 13 && e.source_id == 9 && e.channel == 2 &&
                e.value == .8f);
        ids[i] = e.note_id;
    }
    REQUIRE(ids[0] != ids[1] && ids[1] != ids[2] && ids[0] != ids[2]);
    a.values[1] = -3; // held notes keep their original pitches
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, 0, 9, 2, 9})});
    REQUIRE(a.r.count == 3);
    for (int i = 0; i < 3; ++i)
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].key == expected[i] &&
                a.r.events[i].note_id == ids[i] && a.r.events[i].offset == 9);
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, 1, 9, 2})});
    REQUIRE(a.r.count == 3 && a.r.events[1].key == 57 && a.r.events[2].key == 67);
}
static void identity_and_expression() {
    Rig a;
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, 5, 1}), note(WS2_NOTE_ON, {60, 5, 2})});
    REQUIRE(a.r.count == 6);
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, 5, 1})});
    REQUIRE(a.r.count == 3);
    for (uint32_t i = 0; i < a.r.count; ++i) REQUIRE(a.r.events[i].source_id == 1);
    a.r.clear();
    ws2_event ex = note(WS2_NOTE_EXPRESSION, {60, 5, 2});
    ex.expression = WS2_EX_PRESSURE;
    ex.value = .6f;
    a.run({ex});
    REQUIRE(a.r.count == 3);
    REQUIRE(a.r.events[0].note_id != 5 && a.r.events[0].expression == WS2_EX_PRESSURE);
    a.r.clear();
    a.run({note(WS2_NOTE_CHOKE, {0, -1, 2})});
    REQUIRE(a.r.count == 3);
    for (uint32_t i = 0; i < a.r.count; ++i) REQUIRE(a.r.events[i].type == WS2_NOTE_OFF);
}
static void anonymous_lifo_and_duplicate() {
    Rig a;
    a.values[3] = 4;
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, -1}), note(WS2_NOTE_ON, {60, -1})});
    REQUIRE(a.r.count == 6);
    const auto newest_id = a.r.events[3].note_id;
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, -1})});
    REQUIRE(a.r.count == 3 && a.r.events[0].note_id == newest_id);
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, -1})});
    REQUIRE(a.r.count == 3);
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, -1})});
    REQUIRE(a.r.count == 0);
}
static void queue_recovery_and_instance_ids() {
    Rig a(17), b(18);
    a.r.clear(1);
    a.run({note(WS2_NOTE_ON, {60})});
    REQUIRE(a.r.count == 1);
    const int32_t accepted = a.r.events[0].note_id;
    a.r.clear(0);
    a.run({note(WS2_NOTE_OFF, {60})});
    REQUIRE(a.r.count == 0);
    a.r.clear();
    a.run({});
    REQUIRE(a.r.count == 1 && a.r.events[0].type == WS2_NOTE_OFF && a.r.events[0].note_id == accepted &&
            a.r.events[0].offset == 0);
    b.r.clear();
    b.run({note(WS2_NOTE_ON, {60})});
    REQUIRE(b.r.count == 3);
    REQUIRE((uint32_t(accepted) >> 20) == 17 && (uint32_t(b.r.events[0].note_id) >> 20) == 18);
}
static void frames_and_realtime() {
    for (uint32_t frames : {1u, 17u, 128u, 256u}) {
        Rig a;
        a.r.clear();
        size_t allocations = 0;
        {
            allocation_watch::Scope scope;
            a.run({note(WS2_NOTE_ON, {60, 0})});
            a.run({note(WS2_NOTE_OFF, {60, 0})}, frames);
            allocations = scope.allocations();
        }
        REQUIRE(allocations == 0 && a.r.count == 6);
        a.desc->reset(a.state);
        a.r.clear();
        a.run({note(WS2_NOTE_OFF, {60, 0})});
        REQUIRE(a.r.count == 0);
    }
}
static void explicit_last_wins_and_same_offset() {
    Rig a;
    a.run({note(WS2_NOTE_ON, {60, 0})});
    const auto first = a.r.events;
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {62, 0, 1, 0, 7})});
    REQUIRE(a.r.count == 6);
    for (uint32_t i = 0; i < 3; ++i) {
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].note_id == first[i].note_id);
        REQUIRE(a.r.events[i + 3].type == WS2_NOTE_ON && a.r.events[i + 3].offset == 7);
    }
    const auto replacement = a.r.events;
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, 0})}); // Key cannot distinguish a retired explicit identity.
    REQUIRE(a.r.count == 3);
    for (uint32_t i = 0; i < 3; ++i)
        REQUIRE(a.r.events[i].note_id == replacement[i + 3].note_id && a.r.events[i].type == WS2_NOTE_OFF);
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {62, 0})});
    REQUIRE(a.r.count == 0);
    a.run({note(WS2_NOTE_ON, {60, 1})});
    const auto held = a.r.events;
    a.r.clear(3);
    // Deliberately present the attack first; releases own the same-offset capacity.
    a.run({note(WS2_NOTE_ON, {65, 2, 1, 0, 9}), note(WS2_NOTE_OFF, {60, 1, 1, 0, 9})});
    REQUIRE(a.r.count == 3);
    for (uint32_t i = 0; i < 3; ++i)
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].note_id == held[i].note_id &&
                a.r.events[i].offset == 9);
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {65, 2})});
    REQUIRE(a.r.count == 0); // Refused attacks own no future releases.
}
static void full_capacity_and_recovery() {
    Rig a;
    a.values[4] = a.values[6] = 1;
    for (int id = 0; id < 16; ++id) a.run({note(WS2_NOTE_ON, {60, id})});
    REQUIRE(a.r.count == 80);
    const auto attacks = a.r.events;
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, 16})});
    REQUIRE(a.r.count == 0);
    a.r.refuse_off = true;
    for (int id = 0; id < 16; ++id) a.run({note(WS2_NOTE_OFF, {60, id})});
    for (int block = 0; block < 3; ++block) a.run({note(WS2_NOTE_ON, {60, 16})});
    REQUIRE(a.r.count == 0); // All 80 pending releases still reserve their slots.
    a.r.refuse_off = false;
    a.r.clear(1);
    a.run({note(WS2_NOTE_ON, {60, 16})});
    REQUIRE(a.r.count == 1 && a.r.events[0].note_id == attacks[0].note_id);
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {60, 16})});
    REQUIRE(a.r.count == 84);
    for (uint32_t i = 0; i < 79; ++i)
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].note_id == attacks[i + 1].note_id &&
                a.r.events[i].offset == 0);
    for (uint32_t i = 79; i < 84; ++i) REQUIRE(a.r.events[i].type == WS2_NOTE_ON);
    const auto recovered = a.r.events;
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60, 16})});
    REQUIRE(a.r.count == 5);
    for (uint32_t i = 0; i < 5; ++i)
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].note_id == recovered[i + 79].note_id);
}
static void sequence_wrap_skips_live_and_pending() {
    Rig a(17);
    Chord module;
    module.tag = 17;
    a.direct = &module; // Control the counter without changing production state/ABI.
    a.values[0] = a.values[2] = 0;
    a.run({note(WS2_NOTE_ON, {60, 0}), note(WS2_NOTE_ON, {61, 1})});
    REQUIRE(a.r.count == 2);
    const auto active_id = a.r.events[0].note_id, pending_id = a.r.events[1].note_id;
    a.r.clear();
    a.r.refuse_off = true;
    a.run({note(WS2_NOTE_OFF, {61, 1})});
    module.seq = Chord::kSeqMask - 1;
    a.run({note(WS2_NOTE_ON, {62, 2})});
    REQUIRE(a.r.count == 1 && (uint32_t(a.r.events[0].note_id) & Chord::kSeqMask) == Chord::kSeqMask);
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {63, 3}), note(WS2_NOTE_ON, {64, 4})});
    REQUIRE(a.r.count == 2);
    REQUIRE((uint32_t(a.r.events[0].note_id) & Chord::kSeqMask) == 0);
    REQUIRE((uint32_t(a.r.events[1].note_id) & Chord::kSeqMask) == 3);
    REQUIRE(a.r.events[1].note_id != active_id && a.r.events[1].note_id != pending_id);
    a.r.refuse_off = false;
    a.r.clear();
    a.run({note(WS2_NOTE_CHOKE, {0, -1, UINT32_MAX})});
    REQUIRE(a.r.count == 5);
    for (uint32_t i = 0; i < a.r.count; ++i) {
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && (uint32_t(a.r.events[i].note_id) >> 20) == 17);
        for (uint32_t j = 0; j < i; ++j) REQUIRE(a.r.events[i].note_id != a.r.events[j].note_id);
    }
}
static void instance_fan_in() {
    Rig a(17), b(18);
    b.event_out[0].ctx = &a.r;
    a.run({note(WS2_NOTE_ON, {60})});
    b.run({note(WS2_NOTE_ON, {60})});
    REQUIRE(a.r.count == 6);
    const auto attacks = a.r.events;
    for (uint32_t i = 0; i < 6; ++i) {
        REQUIRE(attacks[i].source_id == 1);
        for (uint32_t j = 0; j < i; ++j) REQUIRE(attacks[i].note_id != attacks[j].note_id);
    }
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {60})});
    b.run({note(WS2_NOTE_OFF, {60})});
    REQUIRE(a.r.count == 6);
    for (uint32_t i = 0; i < 6; ++i)
        REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].note_id == attacks[i].note_id);
}
static void keyboard_chord_cv_graph() {
    for (uint32_t frames : {1u, 17u, 128u, kFrames}) {
        wirescape::engine2::Config config;
        config.max_block = kFrames;
        wirescape::engine2::Engine engine(config);
        REQUIRE(engine.register_producer() == 0);
        REQUIRE(engine.add_node(1, ws::Module<ws2ports::HostKeyboard>::descriptor()));
        REQUIRE(engine.add_node(2, ws::Module<Chord>::descriptor(), {2, 0, 0, 0}));
        REQUIRE(engine.add_node(3, ws::Module<ws2test::NotesToCv>::descriptor(), {3}));
        REQUIRE(engine.connect(1, 3, 2, 0) && engine.connect(2, 0, 3, 0));
        REQUIRE(engine.output(3, 1, 0) && engine.prepare());
        REQUIRE(engine.enqueue(0, 1, WS2_DIRECT_PORT, note(WS2_NOTE_ON, {60}), 0) == WS2_OK);
        float samples[kFrames]{};
        float *rows[]{samples};
        {
            allocation_watch::Scope scope;
            REQUIRE(engine.render(rows, 1, frames) == WS2_OK);
            REQUIRE(scope.allocations() == 0);
        }
        REQUIRE(engine.output_channels(3, 0) == 3);
        const float pitches[]{0, 4.f / 12, 7.f / 12};
        for (uint32_t voice = 0; voice < 3; ++voice) {
            REQUIRE(std::abs(engine.output_sample(3, 0, voice, frames - 1) - pitches[voice]) < 1e-6f);
            REQUIRE(engine.output_sample(3, 1, voice, frames - 1) == 1);
        }
        REQUIRE(engine.enqueue(0, 1, WS2_DIRECT_PORT, note(WS2_NOTE_OFF, {60}), frames) == WS2_OK);
        REQUIRE(engine.render(rows, 1, frames) == WS2_OK);
        for (uint32_t voice = 0; voice < 3; ++voice) REQUIRE(engine.output_sample(3, 1, voice, frames - 1) == 0);
    }
}

static void effective_modulation() {
    const auto *desc = ws::Module<Chord>::descriptor();
    REQUIRE(desc->param_count == 27);
    const char *ids[] = {"enable1","shift1","enable2","shift2","enable3","shift3","enable4","shift4",
                         "mode","c0","c1","c2","c3","c4","c5","c6","c7","c8","c9","c10","c11",
                         "inversion","voicing","octave","key","scale","size"};
    for (uint32_t i = 0; i < 27; ++i) {
        REQUIRE(std::strcmp(desc->params[i].id, ids[i]) == 0);
        REQUIRE(desc->params[i].flags == (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE));
    }
    // Host supplies effective signals, not setParam changes. All four enables
    // and shifts vary at the event offset; releases must keep attack identities.
    for (uint32_t channels : {1u, 16u}) {
        Rig a;
        a.process.channels = channels;
        float effective[8][kFrames]{};
        for (uint32_t i = 0; i < 8; ++i) {
            a.params_data[i] = effective[i];
            a.params[i].flags = 0;
        }
        const int shifts[] = {-24, -5, 7, 24};
        for (uint32_t i = 0; i < 4; ++i) {
            effective[2*i][17] = 1;
            effective[2*i+1][17] = float(shifts[i]);
        }
        allocation_watch::Scope scope;
        a.run({note(WS2_NOTE_ON, {60, 1, 1, 0, 0}),
               note(WS2_NOTE_ON, {60, 2, 1, 0, 17})});
        REQUIRE(a.r.count == 6 && a.r.events[0].key == 60 && a.r.events[1].key == 60);
        for (uint32_t i = 0; i < 4; ++i)
            REQUIRE(a.r.events[i+2].key == 60 + shifts[i] && a.r.events[i+2].offset == 17);
        const auto attacks = a.r.events;
        a.r.clear();
        a.run({note(WS2_NOTE_OFF, {60, 1}), note(WS2_NOTE_OFF, {60, 2})});
        REQUIRE(a.r.count == 6);
        for (uint32_t i = 0; i < 6; ++i)
            REQUIRE(a.r.events[i].type == WS2_NOTE_OFF && a.r.events[i].key == attacks[i].key &&
                    a.r.events[i].note_id == attacks[i].note_id);
        REQUIRE(scope.allocations() == 0);
    }
    // The engine must accept a cable for every declared parameter.
    wirescape::engine2::Engine engine(wirescape::engine2::Config{});
    REQUIRE(engine.add_node(1, ws::Module<ws2test::Rows>::descriptor()));
    REQUIRE(engine.add_node(2, desc, {2, 0, 0, 0}));
    for (uint32_t i = 0; i < 27; ++i)
        REQUIRE(engine.modulate(1, 0, 2, i, 1.f));
}

// chord-ui: modes 1 (a chord per input pitch class) and 2 (diatonic chords), mirrored by chordVoicing.ts.
enum : uint32_t { kMode = 8, kC0 = 9, kInv = 21, kVoicing = 22, kOctave = 23, kKey = 24, kScale = 25, kSize = 26 };
struct Played {
    int keys[8]{};
    uint32_t n = 0;
};
static Played play(Rig &a, int key) {
    a.r.clear();
    a.run({note(WS2_NOTE_ON, {key, -1})});
    Played p;
    for (uint32_t i = 0; i < a.r.count; ++i) {
        REQUIRE(a.r.events[i].type == WS2_NOTE_ON && p.n < 8);
        p.keys[p.n++] = a.r.events[i].key;
    }
    a.r.clear();
    a.run({note(WS2_NOTE_OFF, {key, -1})});
    REQUIRE(a.r.count == p.n);
    return p;
}
static void expect_keys(const Played &p, std::initializer_list<int> want) {
    REQUIRE(p.n == want.size());
    uint32_t i = 0;
    for (int k : want) REQUIRE(p.keys[i++] == k);
}
static void mode1_named_chords() {
    Rig a;
    a.values[kMode] = 1;
    a.values[kC0 + 2] = 2; // D: min
    expect_keys(play(a, 62), {62, 65, 69});
    a.values[kC0 + 2] = 15; // D: m9
    expect_keys(play(a, 62), {62, 65, 69, 72, 76});
    expect_keys(play(a, 61), {61}); // C#: c1 = 0, a single note
    expect_keys(play(a, 60), {60, 64, 67}); // C: default c0 = 1 (major)
    expect_keys(play(a, 71), {71, 74, 77}); // B: default c11 = 3 (dim)
}
static void inversion_voicing_octave() {
    Rig a;
    a.values[kMode] = 1;
    a.values[kInv] = 1;
    expect_keys(play(a, 60), {64, 67, 72}); // C/E
    a.values[kInv] = 3;
    a.values[kC0] = 7; // (5): two notes, inversion capped at 1
    expect_keys(play(a, 60), {67, 72});
    a.values[kC0] = 0; // single note: no inversion
    expect_keys(play(a, 60), {60});
    a.values[kInv] = 0;
    a.values[kC0] = 8; // maj7
    a.values[kVoicing] = 1; // Drop 2: G C E B
    expect_keys(play(a, 60), {55, 60, 64, 71});
    a.values[kVoicing] = 3; // Open: +12 on sorted index 1 and 3
    expect_keys(play(a, 60), {60, 67, 76, 83});
    a.values[kC0] = 1;
    expect_keys(play(a, 60), {60, 67, 76});
    a.values[kVoicing] = 2; // Spread: the lowest -12
    expect_keys(play(a, 60), {48, 64, 67});
    a.values[kVoicing] = 1; // Drop 2 on a triad: the second-highest (E) -12
    expect_keys(play(a, 60), {52, 60, 67});
    a.values[kVoicing] = 0;
    a.values[kOctave] = 2;
    expect_keys(play(a, 60), {84, 88, 91});
    a.values[kOctave] = -2;
    expect_keys(play(a, 60), {36, 40, 43});
    a.values[kOctave] = 0;
    expect_keys(play(a, 127), {127}); // B dim: 130 and 133 are dropped
    a.values[kOctave] = -2;
    expect_keys(play(a, 5), {}); // every key below 0: nothing plays
}
static void mode2_diatonic() {
    Rig a;
    a.values[kMode] = 2; // key C, scale Major (defaults)
    expect_keys(play(a, 62), {62, 65, 69});
    expect_keys(play(a, 59), {59, 62, 65});
    expect_keys(play(a, 61), {60, 64, 67}); // C# snaps to C: a tie goes below
    a.values[kSize] = 1;
    expect_keys(play(a, 67), {67, 71, 74, 77}); // G7
    a.values[kKey] = 9;
    a.values[kScale] = 10; // A minor pentatonic: every second scale note
    expect_keys(play(a, 57), {57, 62, 67, 72});
    a.values[kSize] = 0;
    expect_keys(play(a, 57), {57, 62, 67});
    a.values[kKey] = 0;
    a.values[kScale] = 1;
    expect_keys(play(a, 127), {127}); // G at 127: the stack stops early
    a.values[kInv] = 2;
    a.values[kOctave] = -1;
    expect_keys(play(a, 62), {57, 62, 65}); // Dm second inversion, an octave down
}
static void readouts_and_count() {
    Rig a;
    REQUIRE(Chord::readouts.size() == 4 && std::strcmp(Chord::readouts[0].id, "root") == 0 &&
            std::strcmp(Chord::readouts[3].id, "count") == 0);
    a.run({});
    REQUIRE(a.readout_slots[0] == -1 && a.readout_slots[1] == 0 && a.readout_slots[2] == 0 && a.readout_slots[3] == 0);
    a.values[kMode] = 2;
    a.run({note(WS2_NOTE_ON, {61, 4})});
    REQUIRE(a.readout_slots[0] == 60 && a.readout_slots[1] == 0 && a.readout_slots[2] == 1 && a.readout_slots[3] == 1);
    a.run({note(WS2_NOTE_ON, {62, 5})});
    REQUIRE(a.readout_slots[0] == 62 && a.readout_slots[2] == 2 && a.readout_slots[3] == 2);
    a.run({note(WS2_NOTE_OFF, {61, 4}), note(WS2_NOTE_OFF, {62, 5})});
    REQUIRE(a.readout_slots[0] == 62 && a.readout_slots[2] == 0 && a.readout_slots[3] == 2);
    a.run({note(WS2_NOTE_ON, {62, 6})}); // the same chord again still counts
    REQUIRE(a.readout_slots[0] == 62 && a.readout_slots[2] == 1 && a.readout_slots[3] == 3);
    a.run({note(WS2_NOTE_OFF, {62, 6})});
    a.values[kMode] = 1;
    a.values[kC0 + 2] = 2;
    a.run({note(WS2_NOTE_ON, {62, 7})});
    REQUIRE(a.readout_slots[0] == 62 && a.readout_slots[1] == 2 && a.readout_slots[3] == 4);
    a.run({note(WS2_NOTE_OFF, {62, 7})});
    a.values[kMode] = 0;
    a.run({note(WS2_NOTE_ON, {64, 8})});
    REQUIRE(a.readout_slots[0] == 64 && a.readout_slots[1] == 0 && a.readout_slots[3] == 5);
    a.desc->reset(a.state);
    a.run({});
    REQUIRE(a.readout_slots[0] == -1 && a.readout_slots[2] == 0 && a.readout_slots[3] == 0);
    // Modes 1 and 2 stay allocation-free.
    a.values[kMode] = 2;
    a.values[kSize] = 1;
    a.values[kVoicing] = 3;
    allocation_watch::Scope scope;
    a.run({note(WS2_NOTE_ON, {60, 9})});
    a.run({note(WS2_NOTE_OFF, {60, 9})});
    REQUIRE(scope.allocations() == 0);
}

int main() {
    effective_modulation();
    major_and_held_edit();
    identity_and_expression();
    anonymous_lifo_and_duplicate();
    queue_recovery_and_instance_ids();
    frames_and_realtime();
    explicit_last_wins_and_same_offset();
    full_capacity_and_recovery();
    sequence_wrap_skips_live_and_pending();
    instance_fan_in();
    keyboard_chord_cv_graph();
    mode1_named_chords();
    inversion_voicing_octave();
    mode2_diatonic();
    readouts_and_count();
}

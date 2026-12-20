// SPDX-License-Identifier: GPL-3.0-only
// essentials.sequencer adapter tests, through the ABI descriptor: descriptor and IDs, the data slot, a played
// pattern on the outputs, chord channels, live slot edits, host stop, the Reset input and param, the Clock
// input, Pattern In (a stub sender feeding the wire format as message events), readouts, state, no allocation.
#include "../../../tests/native/abi2/allocation_watch.h"
#include "../dsp.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "sequencer adapter test line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

namespace {
using Seq = wsmod::Sequencer;
using Mod = ws::Module<Seq>;
using seqk::Pattern;
using seqk::note_step;
constexpr double kRate = 48000;
constexpr double kSixteenth = kRate * 60. / 120. / 4.;

std::unique_ptr<Pattern> pattern() {
    auto p = std::make_unique<Pattern>();
    std::memset(p.get(), 0, sizeof(Pattern));
    p->format = 1;
    for (auto &t : p->tracks) { t.length = 16; t.speed = seqk::k16; t.count = 64; }
    return p;
}

struct Fixture {
    static constexpr uint32_t frames = 200;  // not a divisor of a sixteenth, on purpose
    const ws2_descriptor *d = Mod::descriptor();
    struct Pool { alignas(64) unsigned char bytes[1 << 20]; size_t used = 0; };
    std::unique_ptr<Pool> pool = std::make_unique<Pool>();
    void *state = nullptr;
    ws2_host host{};
    ws2_config config{};
    std::vector<float> storage;
    std::vector<const float *> ip, pp;
    std::vector<float *> op;
    std::vector<ws2_signal> ins, pars;
    std::vector<ws2_signal_out> outs;
    std::unique_ptr<Pattern> pat = pattern();
    ws2_data slot{};
    ws2_transport transport{sizeof(ws2_transport), WS2_PLAYING, 120, 0, 0, 4, 4, 0, 0};
    ws2_process proc{};
    std::vector<ws2_event> events;
    std::vector<std::vector<uint8_t>> payloads;
    float readouts[8]{};
    uint32_t max_channels;
    uint64_t frame = 0;
    bool record = true;
    std::vector<float> history[20];
    static void *WS2_CALL alloc(void *ctx, size_t bytes, size_t align, uint32_t) {
        auto &p = *static_cast<Pool *>(ctx);
        p.used = (p.used + align - 1) & ~(align - 1);
        if (p.used + bytes > sizeof(p.bytes)) return nullptr;
        void *r = p.bytes + p.used; p.used += bytes; return r;
    }
    float *buf(size_t i) { return storage.data() + i * frames; }
    explicit Fixture(uint32_t max_ch = 16) : max_channels(max_ch) {
        host = {sizeof(host), pool.get(), alloc};
        config = {sizeof(config), kRate, frames, max_channels, 42, nullptr, 0};
        state = d->create(&host);
        CHECK(state && d->prepare(state, &config, &host) == WS2_OK);
        const uint32_t ni = d->input_count, no = d->output_count, np = d->param_count;
        storage.assign(size_t(ni + np + no) * max_channels * frames, 0.f);
        ip.resize(size_t(ni) * max_channels); pp.resize(np); op.resize(size_t(no) * max_channels);
        size_t at = 0;
        for (uint32_t i = 0; i < ni; ++i) for (uint32_t c = 0; c < max_channels; ++c) ip[i * max_channels + c] = buf(at++);
        for (uint32_t i = 0; i < np; ++i) { pp[i] = buf(at); buf(at++)[0] = d->params[i].initial; }
        for (uint32_t i = 0; i < no; ++i) for (uint32_t c = 0; c < max_channels; ++c) op[i * max_channels + c] = buf(at++);
        ins.resize(ni); pars.resize(np); outs.resize(no);
        for (uint32_t i = 0; i < ni; ++i) ins[i] = {sizeof(ws2_signal), &ip[i * max_channels], 0, WS2_CONSTANT};
        for (uint32_t i = 0; i < np; ++i) pars[i] = {sizeof(ws2_signal), &pp[i], 1, WS2_CONSTANT};
        for (uint32_t i = 0; i < no; ++i) outs[i] = {sizeof(ws2_signal_out), &op[i * max_channels], 1, 0, max_channels};
        slot = {sizeof(ws2_data), pat.get(), uint32_t(sizeof(Pattern)), 1};
        proc.struct_size = sizeof(proc);
        proc.frames = frames; proc.channels = 1; proc.sample_rate = kRate;
        proc.input_count = ni; proc.output_count = no; proc.param_count = np;
        proc.inputs = ins.data(); proc.outputs = outs.data(); proc.params = pars.data();
        proc.events = {sizeof(ws2_event_list), 0, nullptr};
        proc.transport = &transport;
        proc.data_count = 1; proc.data = &slot;
        proc.readout_count = 6; proc.readouts = readouts;
    }
    ~Fixture() { d->destroy(state); }
    uint32_t param_index(const char *id) const {
        for (uint32_t i = 0; i < d->param_count; ++i) if (!std::strcmp(d->params[i].id, id)) return i;
        CHECK(!"unknown param"); return 0;
    }
    void set(const char *id, float v) { const_cast<float *>(pp[param_index(id)])[0] = v; }
    uint32_t out_index(const char *id) const {
        for (uint32_t i = 0; i < d->output_count; ++i) if (!std::strcmp(d->outputs[i].id, id)) return i;
        CHECK(!"unknown output"); return 0;
    }
    const float *out(const char *id, uint32_t ch = 0) { return op[out_index(id) * max_channels + ch]; }
    // A stub sender: queue one wire message for the next block.
    void send(const uint8_t *m, uint32_t n) {
        payloads.emplace_back(m, m + n);
        ws2_event e{};
        e.struct_size = sizeof(e); e.type = WS2_MESSAGE; e.port = Seq::iPattern; e.offset = 0;
        e.message_kind = WS2_MSG_BYTES; e.bytes = n;
        events.push_back(e);
    }
    void run(uint32_t blocks = 1) {
        for (uint32_t k = 0; k < blocks; ++k) {
            for (size_t i = 0; i < events.size(); ++i) events[i].data = payloads[i].data();
            proc.events = {sizeof(ws2_event_list), uint32_t(events.size()), events.data()};
            CHECK(d->process(state, &proc) == WS2_OK);
            events.clear(); payloads.clear();
            proc.events = {sizeof(ws2_event_list), 0, nullptr};
            if (record) for (uint32_t o = 0; o < 20; ++o) history[o].insert(history[o].end(), op[o * max_channels], op[o * max_channels] + frames);
            proc.frame_position += frames;
            frame += frames;
            if (transport.flags & WS2_PLAYING) transport.beat += frames * 120. / 60. / kRate;
        }
    }
    void run_frames(double n) { run(uint32_t(std::ceil(n / frames))); }
    std::vector<size_t> rises(const char *id) {
        const auto &x = history[out_index(id)];
        std::vector<size_t> e;
        for (size_t i = 0; i < x.size(); ++i) if (x[i] > .5f && (i == 0 || x[i - 1] <= .5f)) e.push_back(i);
        return e;
    }
};
bool near(size_t at, double want, double tol = 1.5) { return std::fabs(double(at) - want) <= tol; }

void descriptor() {
    const auto *d = Mod::descriptor();
    CHECK(std::string(d->id) == "essentials.sequencer" && std::string(d->name) == "Sequencer" && d->version == 1);
    CHECK(d->input_count == 4 && d->output_count == 20 && d->param_count == 13);
    const char *in[] = {"clock", "reset", "run", "pattern_in"};
    for (uint32_t i = 0; i < 4; ++i) CHECK(std::string(d->inputs[i].id) == in[i]);
    CHECK(d->inputs[3].kind == WS2_EVENT && d->inputs[3].hint == WS2_EV_MESSAGE);
    const char *suffix[] = {"pitch", "gate", "velocity", "mod1", "mod2"};
    for (uint32_t t = 0; t < 4; ++t)
        for (uint32_t k = 0; k < 5; ++k)
            CHECK(std::string(d->outputs[t * 5 + k].id) == "t" + std::to_string(t + 1) + "_" + suffix[k]);
    const char *params[] = {"run", "reset", "swing", "clock_ppq", "t1_on", "t1_mute", "t2_on", "t2_mute",
                            "t3_on", "t3_mute", "t4_on", "t4_mute", "use_input"};
    for (uint32_t i = 0; i < 13; ++i) {
        CHECK(std::string(d->params[i].id) == params[i]);
        CHECK(d->params[i].legacy_index == i);
        CHECK(d->params[i].initial >= d->params[i].minimum && d->params[i].initial <= d->params[i].maximum);
    }
    CHECK(d->data_slot_count == 1 && std::string(d->data_slots[0].id) == "pattern");
    CHECK(d->data_slots[0].bytes == sizeof(Pattern) && d->data_slots[0].field_count == 17);
    const auto *f = d->data_slots[0].fields;
    CHECK(std::string(f[0].id) == "format");
    for (uint32_t t = 0; t < 4; ++t) {
        const std::string n = "t" + std::to_string(t + 1);
        CHECK(n + "_length" == f[1 + 4 * t].id && n + "_speed" == f[2 + 4 * t].id && n + "_count" == f[3 + 4 * t].id);
        CHECK(n + "_steps" == f[4 + 4 * t].id && f[4 + 4 * t].length_field == 3 + 4 * t && f[4 + 4 * t].count == 64);
        CHECK(f[4 + 4 * t].stride == sizeof(seqk::Step) && f[4 + 4 * t].field_count == 11);
    }
    CHECK(d->readout_count == 6 && std::string(d->readouts[4].id) == "source");
}

void plays_pattern_without_allocating() {
    auto f = std::make_unique<Fixture>();
    f->pat->tracks[0].steps[0] = note_step(72, .5f, 50);
    f->pat->tracks[0].steps[4] = note_step(48, 1.f, 50);
    f->pat->tracks[0].steps[4].mod1 = .4f;
    {
        auto g = std::make_unique<Fixture>();
        std::memcpy(g->pat.get(), f->pat.get(), sizeof(Pattern));
        g->record = false;
        g->run();
        allocation_watch::Scope watch;
        g->run_frames(kSixteenth * 8);
        CHECK(watch.allocations() == 0);
    }
    f->run_frames(kSixteenth * 8);
    const auto up = f->rises("t1_gate");
    CHECK(up.size() == 2 && near(up[0], 0) && near(up[1], 4 * kSixteenth));
    CHECK(f->history[f->out_index("t1_pitch")][10] == 1.f && f->history[f->out_index("t1_velocity")][10] == .5f);
    CHECK(f->history[f->out_index("t1_mod1")][up[1] + 10] == .4f);
    CHECK(f->readouts[0] == 7.f && f->readouts[1] == 7.f && f->readouts[4] == 0.f);
    CHECK(f->outs[f->out_index("t1_pitch")].channels == 1);
}

void chords_and_live_edits() {
    auto f = std::make_unique<Fixture>();
    f->run_frames(kSixteenth * 2.5);
    CHECK(f->rises("t2_gate").empty());
    // A live slot edit (a new serial, as setData does) is heard on the next step.
    seqk::Step chord = note_step(60);
    chord.key_count = 3; chord.keys[1] = 63; chord.keys[2] = 67;
    f->pat->tracks[1].steps[3] = chord;
    f->slot.serial = 2;
    f->run_frames(kSixteenth * 1.2);
    const auto up = f->rises("t2_gate");
    CHECK(up.size() == 1 && near(up[0], 3 * kSixteenth, 2));
    CHECK(f->outs[f->out_index("t2_gate")].channels == 3 && f->outs[f->out_index("t2_pitch")].channels == 3);
    CHECK(f->outs[f->out_index("t2_mod1")].channels == 1);
    CHECK(std::fabs(f->out("t2_pitch", 1)[0] - 3.f / 12.f) < 1e-6f && std::fabs(f->out("t2_pitch", 2)[0] - 7.f / 12.f) < 1e-6f);
    // Only two channels available: the chord is cut to two.
    auto g = std::make_unique<Fixture>(2);
    g->pat->tracks[0].steps[0] = chord;
    g->run(2);
    CHECK(g->outs[g->out_index("t1_gate")].channels == 2);
}

void host_stop_reset_and_clock() {
    auto f = std::make_unique<Fixture>();
    for (uint32_t i = 0; i < 16; ++i) f->pat->tracks[0].steps[i] = note_step(60, .8f, 100);
    f->run_frames(kSixteenth * 2.5);
    f->transport.flags = 0;  // host stops
    f->run_frames(kSixteenth * 2);
    CHECK(f->out("t1_gate")[f->frames - 1] == 0.f);
    const size_t before = f->rises("t1_gate").size();
    f->run_frames(kSixteenth * 2);
    CHECK(f->rises("t1_gate").size() == before);
    f->transport.flags = WS2_PLAYING;
    f->run_frames(kSixteenth * 1);
    CHECK(f->rises("t1_gate").size() == before + 1);
    // Reset param: step 1 now.
    f->set("reset", 1);
    f->run();
    f->set("reset", 0);
    CHECK(f->readouts[0] == 0.f);
    // Reset input edge mid-block.
    f->run_frames(kSixteenth * 3);
    float *rin = const_cast<float *>(f->ip[Seq::iReset * f->max_channels]);
    f->ins[Seq::iReset] = {sizeof(ws2_signal), &f->ip[Seq::iReset * f->max_channels], 1, WS2_CONNECTED};
    for (uint32_t i = 50; i < 90; ++i) rin[i] = 1.f;
    const size_t at = f->history[0].size();
    f->run();
    std::fill_n(rin, Fixture::frames, 0.f);
    CHECK(f->readouts[0] == 0.f);
    const auto up = f->rises("t1_gate");
    CHECK(up.back() >= at + 50 && up.back() <= at + 50 + 49);  // retrigger gap after the edge
    // A patched clock drives it, one sixteenth per pulse at the default 4 PPQ; the host is ignored.
    auto g = std::make_unique<Fixture>();
    for (uint32_t i = 0; i < 16; ++i) g->pat->tracks[0].steps[i] = note_step(60, .8f, 50);
    g->transport.flags = 0;
    float *clk = const_cast<float *>(g->ip[Seq::iClock * g->max_channels]);
    g->ins[Seq::iClock] = {sizeof(ws2_signal), &g->ip[Seq::iClock * g->max_channels], 1, WS2_CONNECTED};
    for (int pulse = 0; pulse < 5; ++pulse) {
        std::fill_n(clk, Fixture::frames, 0.f);
        for (uint32_t i = 0; i < 20; ++i) clk[i] = 1.f;
        g->run();
        std::fill_n(clk, Fixture::frames, 0.f);
        g->run(9);  // 2000 frames between pulses
    }
    CHECK(g->rises("t1_gate").size() == 5);
}

void pattern_in_plays_and_releases() {
    auto f = std::make_unique<Fixture>();
    f->pat->tracks[0].steps[0] = note_step(60);
    auto sent = pattern();
    sent->tracks[0].steps[0] = note_step(84);
    sent->tracks[3].steps[2] = note_step(36);
    seqwire::encode_pattern(*sent, 1, [&](const uint8_t *m, uint32_t n) { f->send(m, n); });
    f->run();
    CHECK(f->readouts[4] == 1.f && f->readouts[5] == 1.f);
    f->set("reset", 1); f->run(); f->set("reset", 0);
    f->run_frames(kSixteenth * 3);
    CHECK(f->history[f->out_index("t1_pitch")].back() == 2.f);   // key 84 from the cable
    CHECK(f->rises("t4_gate").size() == 1);
    // A single step edit over the cable.
    seqwire::encode_step(0, 4, note_step(96), [&](const uint8_t *m, uint32_t n) { f->send(m, n); });
    f->run_frames(kSixteenth * 2);
    CHECK(f->readouts[5] == 2.f && f->history[f->out_index("t1_pitch")].back() == 3.f);
    // Play Input off: the saved pattern plays again; the input pattern is kept.
    f->set("use_input", 0);
    f->set("reset", 1); f->run(); f->set("reset", 0);
    CHECK(f->readouts[4] == 0.f && f->out("t1_pitch")[5] == 0.f);
    f->set("use_input", 1);
    f->run();
    CHECK(f->readouts[4] == 1.f);
    // State keeps the input pattern across a rebuild.
    std::vector<uint8_t> bytes;
    ws2_writer w{sizeof(w), &bytes, [](void *ctx, const void *data, uint32_t n) {
        auto &v = *static_cast<std::vector<uint8_t> *>(ctx);
        v.insert(v.end(), static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + n);
        return int(WS2_OK); }};
    CHECK(f->d->save_state(f->state, &w) == WS2_OK && bytes.size() > sizeof(Pattern));
    auto g = std::make_unique<Fixture>();
    struct Cursor { const std::vector<uint8_t> *v; size_t at; } cur{&bytes, 0};
    ws2_reader r{sizeof(r), &cur, [](void *ctx, void *data, uint32_t n) {
        auto &c = *static_cast<Cursor *>(ctx);
        if (c.at + n > c.v->size()) return int(WS2_INVALID);
        std::memcpy(data, c.v->data() + c.at, n); c.at += n; return int(WS2_OK); }, uint32_t(bytes.size())};
    CHECK(g->d->load_state(g->state, &r) == WS2_OK);
    g->run();
    CHECK(g->readouts[4] == 1.f);
    // v2 adds Pattern In's swing (4 bytes at the end); a v1 blob (no swing) still loads.
    CHECK(bytes[0] == 2);
    std::vector<uint8_t> v1(bytes.begin(), bytes.end() - 4);
    v1[0] = 1;
    Cursor c1{&v1, 0};
    ws2_reader r1{sizeof(r1), &c1, r.read, uint32_t(v1.size())};
    auto g1 = std::make_unique<Fixture>();
    CHECK(g1->d->load_state(g1->state, &r1) == WS2_OK);
    g1->run();
    CHECK(g1->readouts[4] == 1.f);
    // Truncated state is refused and changes nothing.
    std::vector<uint8_t> half(bytes.begin(), bytes.begin() + bytes.size() / 2);
    Cursor hc{&half, 0};
    ws2_reader hr{sizeof(hr), &hc, r.read, uint32_t(half.size())};
    auto h = std::make_unique<Fixture>();
    CHECK(h->d->load_state(h->state, &hr) != WS2_OK);
    h->run();
    CHECK(h->readouts[4] == 0.f);
    // Release over the cable.
    seqwire::encode_release([&](const uint8_t *m, uint32_t n) { f->send(m, n); });
    f->run();
    CHECK(f->readouts[4] == 0.f);
    // Messages of another kind or on another port are ignored.
    uint8_t junk[8] = {'W', 'S', 'Q', '1', 1, seqwire::kRelease};
    f->send(junk, 8);
    f->events.back().port = Seq::iClock;
    f->run();
    CHECK(f->readouts[4] == 0.f);
}

void hostile_params_and_no_transport() {
    auto f = std::make_unique<Fixture>(1);
    for (uint32_t i = 0; i < 16; ++i) f->pat->tracks[0].steps[i] = note_step(60);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (uint32_t i = 0; i < f->d->param_count; ++i) const_cast<float *>(f->pp[i])[0] = nan;
    f->proc.transport = nullptr;
    f->run(10);
    for (auto &h : f->history) for (float v : h) CHECK(std::isfinite(v));
    // An empty slot (all zero bytes, as a fresh node) is silent and valid.
    std::memset(f->pat.get(), 0, sizeof(Pattern));
    f->slot.serial = 9;
    f->proc.transport = &f->transport;
    for (uint32_t i = 0; i < f->d->param_count; ++i) const_cast<float *>(f->pp[i])[0] = f->d->params[i].initial;
    const size_t before = f->rises("t1_gate").size();
    f->run(100);
    CHECK(f->rises("t1_gate").size() == before);
}
}  // namespace

int main() {
    descriptor();
    plays_pattern_without_allocating();
    chords_and_live_edits();
    host_stop_reset_and_clock();
    pattern_in_plays_and_releases();
    hostile_params_and_no_transport();
    std::puts("sequencer adapter tests passed");
    return 0;
}

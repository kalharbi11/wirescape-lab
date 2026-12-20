// SPDX-License-Identifier: GPL-3.0-only
// Browser demo engine: the real AppEngine catalogue and runtime patch loader
// behind a tiny C API for an AudioWorklet. Commands and renders run on the same
// (worklet) thread, so there is no cross-thread state. Graph edits build a
// candidate on that thread and take the sidecar's live replan (the engine adopts
// the new layout inline, Config::inline_adoption); loadGraph and a refused replan
// crossfade to a whole new engine instead of the sidecar's D5 mute. MIDI arrives
// from Web MIDI through the page (wsw_midi); OSC, audio devices and files do not
// exist here.
#include "web_engine.h"
#include "../../host/document/telemetry_taps.h"
#include "../../host/document/groove_data_migration.h"
#include "../../host/document/io_data_migration.h"
#include "../../engine/data_pack.h"
#include "app_engine.h"
#include "midi_release.h"
#include "wirescape/output_policy.h"
#include "runtime_module_config.h"
#include "runtime_patch.h"
#include "wirescape_sidecar_categories.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

#ifdef WIRESCAPE_SOUND_FIELD_ASSET
// modules/sound_field/recordings.cmake with SOUND_FIELD_RECORDINGS_ASSET: the zeroed buffer the page fills.
namespace sound_field {
extern int16_t kAssetSamples[];
extern const uint32_t kAssetSampleCount;
} // namespace sound_field
#endif

namespace {
using Json = nlohmann::json;
using Owner = std::unique_ptr<AppEngine, void (*)(AppEngine *)>;
constexpr uint32_t kMaxFrames = 1024, kFadeFrames = 480;

struct Refusal {
    std::string code, message;
};
void need(bool ok, const char *code = "invalid", const char *message = "Invalid command") {
    if (!ok) throw Refusal{code, message};
}
uint32_t integer(const Json &v, uint64_t lo = 0, uint64_t hi = UINT32_MAX) {
    need(v.is_number_integer() || v.is_number_unsigned());
    auto n = v.get<int64_t>();
    need(n >= int64_t(lo) && uint64_t(n) <= hi);
    return uint32_t(n);
}
double number(const Json &v, double lo, double hi) {
    need(v.is_number());
    auto n = v.get<double>();
    need(std::isfinite(n) && n >= lo && n <= hi, "refused", "Value outside range");
    return n;
}
const ws2_param *parameter(const ws2_descriptor *d, const std::string &id) {
    for (uint32_t i = 0; i < d->param_count; ++i)
        if (id == d->params[i].id) return &d->params[i];
    throw Refusal{"not-found", "No such parameter"};
}
const ws2_port *port(const ws2_descriptor *d, const std::string &id, bool output) {
    auto *p = output ? d->outputs : d->inputs;
    auto n = output ? d->output_count : d->input_count;
    for (uint32_t i = 0; i < n; ++i)
        if (id == p[i].id) return &p[i];
    throw Refusal{"not-found", "No such port"};
}
Json &node(Json &patch, uint32_t id) {
    for (auto &m : patch["modules"])
        if (m.at("id") == id) return m;
    throw Refusal{"not-found", "No such module"};
}
Json identity(const Json &c) {
    return Json::array({c.at("from").at("module"), c.at("from").at("port"), c.at("to").at("module"),
                        c.at("to").at("port"), c.value("kind", "signal")});
}
// Browser AudioWorklet has no OSC UDP ingress worker. MIDI comes from Web MIDI (wsw_midi).
// Keep the live catalogue and loadGraph/addModule validation on the same gate.
bool web_module(const char *id) { return std::strncmp(id, "osc.", 4) != 0; }

// Web MIDI ingress, mirroring host/midi (Service::midi1 + Service::send) and
// engine/control/midi_host.cpp (subscriptions): midi.in nodes take raw UMP from
// the endpoint their config names (or every enabled input); host.keyboard nodes
// take Note On/Off from every enabled input.
struct MidiRoute {
    uint32_t node = 0;
    bool all = true, keyboard = false;
    std::string name, system_name;
};
struct MidiSource {
    uint32_t id = 0;
    std::string name, system_name;
};

struct Web {
    double rate = 48000;
    wirescape::engine2::Config config{};
    Owner catalogue{nullptr, app_engine_destroy}, live{nullptr, app_engine_destroy}, old{nullptr, app_engine_destroy};
    Json patch;
    uint64_t generation = 0;
    uint32_t fade = 0, frames = 0;
    float left[kMaxFrames]{}, right[kMaxFrames]{}, scratch_l[kMaxFrames]{}, scratch_r[kMaxFrames]{};
    float peak = 0;
    std::set<uint32_t> held;
    std::vector<MidiRoute> routes;   // rebuilt on every commit
    std::vector<MidiSource> sources; // enabled Web MIDI inputs, set by the page
    std::string reply;
    wirescape::document::telemetry::Sampler telemetry;
    std::set<uint32_t> readouts; // subscribeReadouts: the instances whose readouts telemetry carries
    // Host transport (Session::TransportAnchor, TR1h): the beat at `frame` of the live engine's clock.
    struct Transport {
        double bpm = 120, beat = 0;
        bool playing = true;
        uint64_t frame = 0;
    } transport;
    // Output level (capability outputGain): the render ramps from `gain` to `gain_target` over one block,
    // then the desktop's soft limiter (wirescape/output_policy.h). Meters and wsw_peak stay pre-gain.
    double gain_db = 0;
    bool reuse_prepared = true; // Config::prepare_like on live edits (tests compare with it off)
    // Native profiling (web_engine_tests --bench): milliseconds in each stage of the last commit.
    struct Profile {
        double execution = 0, plan = 0, build = 0, replan = 0, reconcile = 0;
    } profile;
    using Clock = std::chrono::steady_clock;
    static double ms_since(Clock::time_point t) {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    }
    float gain = 1, gain_target = 1;

    uint64_t live_frame() const { return live ? app_engine_native(live.get()).meter().frame : 0; }
    double transport_beat() const {
        const auto frame = live_frame();
        if (!transport.playing || frame <= transport.frame) return transport.beat;
        return transport.beat + double(frame - transport.frame) * transport.bpm / (60. * rate);
    }
    // Session::carry_transport: a replacement engine starts at the current beat.
    Transport carry_transport(AppEngine *next) const {
        Transport anchor = transport;
        anchor.beat = transport_beat();
        anchor.frame = 0;
        if (app_engine_native(next).transport(anchor.bpm, anchor.playing, anchor.beat) != WS2_OK) anchor.beat = 0;
        return anchor;
    }
    const ws2_data_slot *data_slot(const ws2_descriptor *d, const std::string &id, uint32_t &index) {
        const auto count =
            d->struct_size >= offsetof(ws2_descriptor, data_slots) + sizeof(d->data_slots) ? d->data_slot_count : 0;
        for (index = 0; index < count; ++index)
            if (id == d->data_slots[index].id) return &d->data_slots[index];
        throw Refusal{"invalid", "data." + id + ": unknown slot"};
    }
    // Session::commit: an edit (not loadGraph) validates every changed or removed data slot as a live edit.
    void validate_data_edits(const Json &candidate) {
        for (const auto &m : candidate["modules"]) {
            const auto data = m.value("data", Json::object());
            need(data.is_object(), "invalid", "data: expected object");
            auto old = std::find_if(patch["modules"].begin(), patch["modules"].end(), [&](const Json &n) {
                return n.at("id") == m.at("id") && n.at("module") == m.at("module");
            });
            const auto prior = old == patch["modules"].end() ? Json::object() : old->value("data", Json::object());
            const auto *d = descriptor(m);
            auto pack = [&](const ws2_data_slot &slot, const Json &value) {
                std::vector<uint8_t> packed;
                std::string diagnostic;
                if (!ws::data_layout::pack_data_slot(slot, value, ws::data_layout::DataLoad::Edit, packed, diagnostic,
                                                     nullptr, app_engine_data_validator(catalogue.get(), d)))
                    throw Refusal{"invalid", diagnostic};
            };
            for (auto it = data.begin(); it != data.end(); ++it) {
                if (prior.contains(it.key()) && prior.at(it.key()) == it.value()) continue;
                uint32_t index = 0;
                pack(*data_slot(d, it.key(), index), it.value());
            }
            const auto count =
                d->struct_size >= offsetof(ws2_descriptor, data_slots) + sizeof(d->data_slots) ? d->data_slot_count : 0;
            for (uint32_t slot = 0; slot < count; ++slot)
                if (prior.contains(d->data_slots[slot].id) && !data.contains(d->data_slots[slot].id))
                    pack(d->data_slots[slot], Json::object()); // removal resets the slot to its defaults
        }
    }

    const ws2_descriptor *descriptor(const Json &m) {
        auto type = m.at("module").get<std::string>();
        auto *d = app_engine_native_descriptor(catalogue.get(), type.c_str());
        need(d && web_module(d->id), "unknown-module", "Module not available in the web demo");
        return d;
    }
    // Mirrors the sidecar's execution normalisation (host/sidecar/session.cpp).
    Json execution(Json p) {
        need(p.is_object() && p.value("format", "") == "wirescape.native.patch" && p.value("version", 0) == 2);
        need(p.at("modules").is_array() && p.at("connections").is_array());
        need(p["modules"].size() <= 64 && p["connections"].size() <= 128, "limit", "Graph capacity exceeded");
        if (!p.contains("settings")) p["settings"] = Json::object();
        std::set<uint32_t> ids;
        uint32_t output = UINT32_MAX;
        for (auto &m : p["modules"]) {
            auto id = integer(m.at("id"));
            need(ids.insert(id).second, "duplicate", "Duplicate module ID");
            auto *d = descriptor(m);
            need(!m.value("inactive", false), "unavailable", "Module is inactive");
            if (!m.contains("version")) m["version"] = d->version;
            // Session::execution: stored I/O rows and legacy Groove patterns become data slots.
            try {
                wirescape::document::migrate_io_module(m);
            } catch (const std::exception &e) {
                const std::string diagnostic = e.what();
                if (diagnostic.rfind("data.", 0) == 0 || diagnostic.rfind("data:", 0) == 0)
                    throw Refusal{"invalid", diagnostic};
                throw Refusal{"refused", "Graph configuration or state refused"};
            }
            try {
                wirescape::document::materialize_groove_legacy_data(m, id);
            } catch (const std::exception &e) {
                throw Refusal{"invalid", e.what()};
            }
            if (std::string(d->id) == "essentials.output") output = std::min(output, id);
            auto values = m.value("parameters", Json::object());
            need(values.is_object());
            for (auto it = values.begin(); it != values.end(); ++it) {
                auto *q = parameter(d, it.key());
                number(it.value(), q->minimum, q->maximum);
            }
        }
        std::set<std::string> edges;
        for (const auto &c : p["connections"]) {
            need(c.is_object());
            auto *fd = descriptor(node(p, integer(c.at("from").at("module"))));
            auto *td = descriptor(node(p, integer(c.at("to").at("module"))));
            auto *f = port(fd, c.at("from").at("port").get<std::string>(), true);
            auto kind = c.at("kind").get<std::string>();
            need(edges.insert(identity(c).dump()).second, "duplicate", "Duplicate connection");
            if (kind == "modulation") {
                auto *q = parameter(td, c.at("to").at("port").get<std::string>());
                need(f->kind == WS2_SIGNAL, "kind-mismatch", "Modulation requires a signal source");
                need(q->flags & WS2_MODULATABLE, "refused", "Parameter cannot be modulated");
                number(c.at("amount"), -1, 1);
            } else {
                need(kind == "event" || kind == "signal");
                auto *t = port(td, c.at("to").at("port").get<std::string>(), false);
                auto expected = kind == "event" ? WS2_EVENT : WS2_SIGNAL;
                need(f->kind == expected && t->kind == expected, "kind-mismatch", "Cable requires matching port kinds");
            }
        }
        if (!p.contains("outputs")) {
            need(output != UINT32_MAX, "refused", "Patch needs an Output module");
            p["outputs"] = Json::array({{{"module", output}, {"port", "audio"}, {"bus_channel", 0}},
                                        {{"module", output}, {"port", "audio"}, {"bus_channel", 1}}});
        }
        return p;
    }
    // Web MIDI routes for the committed patch (engine/control/midi_host.cpp subscriptions()).
    void rebuild_routes() {
        routes.clear();
        for (const auto &m : patch["modules"]) {
            const auto type = m.at("module").get<std::string>();
            MidiRoute r;
            r.node = integer(m.at("id"));
            if (type == "host.keyboard") r.keyboard = true;
            else if (type == "midi.in") {
                const auto c = m.value("config", Json::object());
                r.name = c.is_object() ? c.value("endpoint", std::string("all_enabled")) : "all_enabled";
                r.system_name = c.is_object() ? c.value("system_name", std::string()) : "";
                r.all = r.name == "all_enabled";
            } else continue;
            routes.push_back(std::move(r));
        }
    }
    // A prepared engine for the normalised candidate, with its telemetry taps in `sampler`.
    Owner build(const Json &candidate, wirescape::document::telemetry::Sampler &sampler) {
        std::string error;
        using wirescape::document::load_runtime_patch;
        Owner next(load_runtime_patch(candidate.dump(), catalogue.get(), config, error, &sampler.taps()),
                   app_engine_destroy);
        if (!next) {
            // Explain the fixed-rate module's prepare failure without changing reply fields.
            if (rate != 48000) {
                for (const auto &module : candidate["modules"])
                    if (module.at("module") == "ports.macro_oscillator") {
                        error.insert(0, "ports.macro_oscillator requires 48000 Hz; ");
                        break;
                    }
            }
            // Loader errors are control-path diagnostics; keep messages bounded and valid UTF-8.
            error.resize(std::min(error.size(), size_t(240)));
            for (char &c : error)
                if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126) c = '?';
            std::string message = "Graph configuration refused at ";
            message += std::to_string(static_cast<uint32_t>(rate));
            message += " Hz: ";
            message += error;
            throw Refusal{"refused", std::move(message)};
        }
        return next;
    }
    // Returns true when the running engine was edited in place (the live path),
    // false when a whole new engine replaced it (crossfade). `edit` is false for
    // loadGraph, which always restarts, as the sidecar's D5 path does.
    bool commit(Json candidate, bool edit) {
        auto t = Clock::now();
        profile = {};
        candidate = execution(std::move(candidate));
        // 0008 decision 5: only loadGraph takes the transport from the document; every other
        // commit keeps the live transport (Session::commit).
        if (edit && live) {
            const auto settings = patch.find("settings");
            if (settings != patch.end() && settings->contains("transport"))
                candidate["settings"]["transport"] = settings->at("transport");
            else
                candidate["settings"].erase("transport");
            validate_data_edits(candidate);
        }
        using wirescape::document::telemetry::Sampler;
        auto planned = [&] {
            return Sampler(wirescape::document::telemetry::plan(candidate, catalogue.get(), /*phase_enabled=*/true,
                                                                /*groove_enabled=*/true));
        };
        profile.execution = ms_since(t);
        t = Clock::now();
        Sampler next_telemetry = planned();
        profile.plan = ms_since(t);
        t = Clock::now();
        // On the live path the candidate skips module prepare for every instance the replan keeps
        // (Config::prepare_like): a structural edit no longer re-prepares Tape's, Spectral Blur's or
        // Sound Field's buffers only to throw them away. The fallback below builds in full.
        if (edit && live && reuse_prepared) config.prepare_like = &app_engine_native(live.get());
        Owner next = [&] {
            struct Clear {
                wirescape::engine2::Config &c;
                ~Clear() { c.prepare_like = nullptr; }
            } clear{config};
            return build(candidate, next_telemetry);
        }();
        profile.build = ms_since(t);
        t = Clock::now();
        if (edit && live) {
            // Live path (Session::commit): the running engine keeps every instance whose ID,
            // descriptor and config bytes are unchanged, with its DSP state, held notes and
            // transport; only changed cables, buses and instances ramp. Commands run between
            // renders, so the engine adopts the layout inline. The deadline must be non-zero
            // and within replan's three-block bound; it is never waited on here.
            const auto timeout = uint64_t(3.e9 * config.max_block / config.sample_rate);
            const int result = app_engine_replan(live.get(), next.get(), timeout);
            profile.replan = ms_since(t);
            if (result == WS2_OK) {
                next.reset(); // the candidate's duplicates of retained instances
                telemetry.swap(next_telemetry); // Engine2 counts restart at every replan.
                patch = std::move(candidate);
                rebuild_routes();
                // Held keys stay held on the instances that kept them; with no keyboard left
                // there is nothing to release them on.
                if (std::none_of(routes.begin(), routes.end(), [](const MidiRoute &r) { return r.keyboard; }))
                    held.clear();
                ++generation;
                return true;
            }
            // Replan refused: settings that change engine limits, or A75, a same-ID replacement
            // while its predecessor still fades (two quick config edits to one module). The
            // sidecar answers A75 with busy or defers it (configDeferred), but this engine never
            // advertised either, and RealEngine would roll the user's edit back. Crossfade
            // instead, as every edit did before live edits. A refusal late in replan can leave
            // the candidate bound to the live engine (engine/edit.cpp), so build a fresh one.
            next.reset();
            next_telemetry = planned();
            next = build(candidate, next_telemetry);
        }
        // loadGraph starts at beat 0 from its document; any other replacement keeps the current beat.
        Transport next_transport;
        if (edit && live) {
            next_transport = carry_transport(next.get());
        } else {
            const auto &t = candidate["settings"].value("transport", Json::object());
            next_transport.bpm = t.value("bpm", 120.);
            next_transport.playing = t.value("playing", true);
        }
        if (live) {
            app_engine_panic(live.get());
            old = std::move(live);
            fade = kFadeFrames;
        }
        live = std::move(next);
        transport = next_transport;
        telemetry.swap(next_telemetry); // Reset cumulative event cursors on every commit.
        patch = std::move(candidate);
        held.clear();
        rebuild_routes();
        ++generation;
        return false;
    }
    // applyGraph fast path (web only): a document that differs from the running one only in parameter values,
    // modulation amounts or `ui` needs no new graph. Amounts go to the live edges here and parameters as events
    // in reconcile, exactly as a replan that kept every instance would deliver them, without building a
    // candidate (a 40-module graph's build costs the audio thread several milliseconds). False: commit instead.
    bool retune(Json candidate) {
        if (!live) return false;
        candidate = execution(std::move(candidate));
        const auto settings = patch.find("settings");
        if (settings != patch.end() && settings->contains("transport"))
            candidate["settings"]["transport"] = settings->at("transport");
        else
            candidate["settings"].erase("transport");
        auto shape = [](Json p) {
            p.erase("ui");
            for (auto &m : p["modules"]) m.erase("parameters");
            for (auto &c : p["connections"])
                if (c.value("kind", "") == "modulation") c.erase("amount");
            return p;
        };
        if (shape(candidate) != shape(patch)) return false;
        auto &engine = app_engine_native(live.get());
        const auto &cables = patch.at("connections");
        for (const auto &c : candidate["connections"]) {
            if (c.value("kind", "") != "modulation") continue;
            const auto key = identity(c);
            const auto found = std::find_if(cables.begin(), cables.end(), [&](const Json &o) { return identity(o) == key; });
            if (found == cables.end()) return false;
            if (found->at("amount") == c.at("amount")) continue;
            const auto from = integer(c.at("from").at("module")), to = integer(c.at("to").at("module"));
            auto *source = engine.descriptor(from);
            auto *destination = engine.descriptor(to);
            if (!source || !destination) return false;
            auto *out = port(source, c.at("from").at("port").get<std::string>(), true);
            auto *param = parameter(destination, c.at("to").at("port").get<std::string>());
            // A refusal part way leaves earlier amounts applied; the full commit then sets every amount.
            if (engine.set_mod_amount(from, uint32_t(out - source->outputs), to, uint32_t(param - destination->params),
                                      c.at("amount").get<float>()) != WS2_OK)
                return false;
        }
        patch = std::move(candidate);
        ++generation;
        return true;
    }
    // applyGraph after a successful commit (Session::reconcile_graph, ENGINE_PROTOCOL applyGraph).
    // Never throws: the graph and generation have already advanced, so the reply is ok.
    Json reconcile(const Json &before, bool live_path) {
        Json replaced = Json::array(), unapplied = Json::array();
        std::map<uint32_t, const Json *> prior;
        for (const auto &m : before.at("modules")) prior.emplace(m.at("id").get<uint32_t>(), &m);
        // Replan keeps an instance only when ID, descriptor and config bytes are unchanged.
        auto same_instance = [](const Json &a, const Json &b) {
            const auto type = a.at("module").get<std::string>();
            if (type != b.at("module").get<std::string>()) return false;
            try {
                const auto id = a.at("id").get<uint32_t>();
                using wirescape::document::module_construction_bytes;
                return module_construction_bytes(type, a.value("config", Json::object()), id) ==
                       module_construction_bytes(type, b.value("config", Json::object()), id);
            } catch (...) {
                return false;
            }
        };
        struct Change {
            uint32_t id;
            const ws2_param *param;
            uint32_t index;
            float value;
            Json previous; // the committed value, or null when it was the initial value
        };
        std::vector<Change> changes;
        for (const auto &m : patch.at("modules")) {
            const auto id = m.at("id").get<uint32_t>();
            const auto found = prior.find(id);
            if (found == prior.end()) continue; // created
            const Json &old_module = *found->second;
            if (!same_instance(old_module, m)) {
                replaced.push_back(id);
                continue;
            }
            if (!live_path) continue; // the crossfade rebuilt every instance from the document
            auto *d = app_engine_native_descriptor(catalogue.get(), m.at("module").get<std::string>().c_str());
            if (!d) continue;
            const auto old_values = old_module.value("parameters", Json::object());
            const auto new_values = m.value("parameters", Json::object());
            for (uint32_t i = 0; i < d->param_count; ++i) {
                const auto &p = d->params[i];
                auto value_of = [&](const Json &values) {
                    const auto it = values.find(p.id);
                    return it != values.end() && it->is_number() ? it->get<float>() : p.initial;
                };
                const float from = value_of(old_values), to = value_of(new_values);
                if (from == to) continue;
                const auto it = old_values.find(p.id);
                changes.push_back({id, &p, i, to, it != old_values.end() ? *it : Json(nullptr)});
            }
        }
        // Live parameter events in document order. The sidecar waits up to three block periods
        // for a full queue to drain; here only a render drains it and none can run inside this
        // command, so the first refusal puts that parameter and every later one in `unapplied`,
        // and the committed document keeps their old values.
        auto &engine = app_engine_native(live.get());
        bool full = false;
        for (const auto &c : changes) {
            if (!full) {
                ws2_event e{};
                e.struct_size = sizeof(e);
                e.type = WS2_PARAM;
                e.index = c.index;
                e.value = c.value;
                if (engine.enqueue(0, c.id, WS2_DIRECT_PORT, e, 0, wirescape::engine2::Timing::Immediate) == WS2_OK)
                    continue;
                full = true;
            }
            unapplied.push_back({{"moduleId", c.id}, {"paramId", c.param->id}});
            auto &parameters = node(patch, c.id)["parameters"];
            if (c.previous.is_null()) parameters.erase(c.param->id);
            else parameters[c.param->id] = c.previous;
        }
        return {{"path", live_path ? "live" : "restart"}, {"replaced", std::move(replaced)},
                {"unapplied", std::move(unapplied)}};
    }
    // Between renders, a few times a second: once the edit ramps finish, drop the retired tails
    // (Engine::settle_layout) so removed modules stop costing CPU. The sidecar does this from
    // its status refresh; the worklet from wsw_telemetry, which process() always calls.
    void settle() {
        if (live) app_engine_native(live.get()).refresh_latency();
    }
    // One event from one source to every matching route (host/midi Service::send).
    bool midi_send(const MidiSource &source, const ws2_event &packet) {
        if (!live) return false;
        bool delivered = false;
        auto &engine = app_engine_native(live.get());
        for (const auto &route : routes) {
            const bool matching = route.all || (!route.system_name.empty() ? route.system_name == source.system_name
                                                                             : route.name == source.name);
            if (!matching) continue;
            auto event = packet;
            if (route.keyboard && event.type != WS2_NOTE_CHOKE) {
                const auto word = event.ump[0];
                const auto status = (word >> 20) & 15, velocity = word & 127;
                if ((word >> 28) != 2 || (status != 8 && status != 9)) continue;
                event.type = status == 8 || !velocity ? WS2_NOTE_OFF : WS2_NOTE_ON;
                event.channel = int((word >> 16) & 15);
                event.key = int((word >> 8) & 127);
                event.note_id = -1;
                event.value = float(velocity) / 127.f;
                event.ump_words = event.bytes = 0;
                event.data = nullptr;
            }
            const int result = engine.enqueue(0, route.node, WS2_DIRECT_PORT, event, 0,
                                              wirescape::engine2::Timing::Immediate);
            if (result == WS2_OK) delivered = true;
            else if (event.type == WS2_NOTE_OFF || event.type == WS2_NOTE_CHOKE ||
                     wirescape::engine2::midi_release(event))
                app_engine_panic(live.get()); // a lost release must not leave a stuck note
        }
        return delivered;
    }
    void midi_choke(const MidiSource &source) {
        ws2_event e{};
        e.struct_size = sizeof(e);
        e.type = WS2_NOTE_CHOKE;
        e.source_id = source.id;
        e.channel = -1;
        e.note_id = -1;
        midi_send(source, e);
    }
    // MIDI 1.0 bytes as Service::midi1 validates them: no SysEx, no running status.
    int midi(uint32_t id, uint32_t bytes, uint32_t size) {
        auto source = std::find_if(sources.begin(), sources.end(), [&](const MidiSource &s) { return s.id == id; });
        if (source == sources.end()) return 0;
        if (size == 0) {
            midi_choke(*source);
            return 1;
        }
        const uint32_t status = bytes & 0xff, d1 = (bytes >> 8) & 0xff, d2 = (bytes >> 16) & 0xff;
        const uint32_t wanted = status >= 0xf8 ? 1 : ((status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0 ? 2 : 3);
        if (status < 0x80 || (status >= 0xf0 && status < 0xf8) || size != wanted || (size > 1 && d1 > 127) ||
            (size > 2 && d2 > 127))
            return 0;
        ws2_event e{};
        e.struct_size = sizeof(e);
        e.type = WS2_MIDI;
        e.source_id = id;
        e.channel = -1;
        e.note_id = -1;
        e.ump_words = 1;
        e.ump[0] = (status < 0xf0 ? 0x20000000u : 0x10000000u) | status << 16 | (size > 1 ? d1 << 8 : 0u) |
                   (size > 2 ? d2 : 0u);
        return midi_send(*source, e) ? 1 : 0;
    }
    // The page's enabled inputs. A source that leaves the list releases its notes first.
    void midi_sources(const Json &list) {
        need(list.is_array() && list.size() <= 16, "limit", "At most 16 MIDI inputs");
        std::vector<MidiSource> next;
        for (const auto &s : list) {
            need(s.is_object());
            MidiSource source{integer(s.at("source"), 1), s.at("name").get<std::string>(),
                              s.value("system_name", std::string())};
            for (const auto &other : next) need(other.id != source.id, "duplicate", "Duplicate MIDI source");
            next.push_back(std::move(source));
        }
        for (const auto &old : sources)
            if (std::none_of(next.begin(), next.end(), [&](const MidiSource &s) { return s.id == old.id; }))
                midi_choke(old);
        sources = std::move(next);
    }
    void keyboard(bool on, uint32_t key, float velocity) {
        if (!live) return;
        ws2_event e{};
        e.struct_size = sizeof(e);
        e.type = on ? WS2_NOTE_ON : WS2_NOTE_OFF;
        e.note_id = -1;
        e.key = int32_t(key);
        e.value = velocity;
        for (const auto &m : patch["modules"])
            if (m.at("module") == "host.keyboard")
                need(app_engine_native(live.get())
                             .enqueue(0, integer(m.at("id")), WS2_DIRECT_PORT, e, 0,
                                      wirescape::engine2::Timing::Immediate) == WS2_OK,
                     "busy", "Event queue full");
        if (on) held.insert(key);
        else held.erase(key);
    }
    // Returns the reply's `result`, or null when the command has none.
    Json apply(const Json &command) {
        auto type = command.at("type").get<std::string>();
        if (type == "loadGraph") {
            commit(command.at("patch"), false);
            readouts.clear(); // a new document: the client subscribes again, as on the sidecar
            return nullptr;
        }
        if (type == "panic") {
            if (live) app_engine_panic(live.get());
            held.clear();
            return nullptr;
        }
        if (type == "web.midiSources") {
            midi_sources(command.at("sources"));
            return nullptr;
        }
        if (type == "noteOn" || type == "noteOff") {
            auto key = integer(command.at("note"), 0, 127);
            float velocity = type == "noteOn" ? float(number(command.at("velocity"), 0, 1)) : 0.f;
            keyboard(type == "noteOn", key, velocity);
            return nullptr;
        }
        // Capability outputGain: the live output level in dB, -40..+12, 0 = unity. No graph change,
        // gen unchanged; the render ramps to it over one block. The page keeps the setting.
        if (type == "setOutputGain") {
            gain_db = number(command.at("db"), WS_OUTPUT_GAIN_DB_MIN, WS_OUTPUT_GAIN_DB_MAX);
            gain_target = ws_output_gain_from_db(gain_db);
            return nullptr;
        }
        need(bool(live), "unavailable", "No graph loaded");
        // TR1h (0008 decisions 2-5), Session setTransport: omitted fields keep their value; beat locates.
        if (type == "setTransport") {
            const double bpm = command.contains("bpm") ? number(command.at("bpm"), 20., 300.) : transport.bpm;
            bool playing = transport.playing;
            if (command.contains("playing")) {
                need(command.at("playing").is_boolean());
                playing = command.at("playing").get<bool>();
            }
            std::optional<double> beat;
            if (command.contains("beat")) beat = number(command.at("beat"), 0., std::numeric_limits<double>::max());
            auto &engine = app_engine_native(live.get());
            const auto frame = live_frame();
            const auto current = transport_beat();
            const int result = engine.transport(bpm, playing, beat);
            need(result != WS2_CAPACITY, "busy", "Event queue full");
            need(result == WS2_OK, "unavailable", "Transport unavailable");
            transport.bpm = bpm;
            transport.playing = playing;
            transport.beat = beat.value_or(current);
            transport.frame = frame;
            patch["settings"]["transport"] = {{"bpm", bpm}, {"playing", playing}};
            return nullptr;
        }
        // Session ccMap.set: one CC row through the legacy parser, then a setData of the whole slot.
        if (type == "ccMap.set") {
            const auto id = integer(command.at("moduleId"));
            const auto &m = node(patch, id);
            need(m.at("module") == "midi.cc_to_cv", "not-found", "No such CC mapping module");
            const auto row = integer(command.at("row"), 0, UINT32_MAX);
            need(row < 8, "limit", "CC row capacity exceeded");
            const auto &mapping = command.at("mapping");
            need(mapping.is_object());
            integer(mapping.at("channel"), 0, 16);
            integer(mapping.at("controller"), 0, 127);
            Json rows = Json::array();
            for (uint32_t i = 0; i < row; ++i) rows.push_back(Json::object());
            rows.push_back(mapping);
            Json converted;
            try {
                converted = wirescape::document::legacy_io_data("midi.cc_to_cv", {{"rows", rows}}, id);
            } catch (const std::exception &e) {
                throw Refusal{"invalid", e.what()};
            }
            auto value = m.at("data").at("mapping");
            value["rows"][row] = converted.at("rows").at(row);
            return apply({{"type", "setData"}, {"moduleId", id}, {"slot", "mapping"}, {"value", value}});
        }
        // Session setData: validate and pack on this thread, then one data packet to the running
        // instance; the document changes only when the engine took it.
        if (type == "setData") {
            const auto id = integer(command.at("moduleId"));
            auto &m = node(patch, id);
            const auto *d = descriptor(m);
            need(command.at("slot").is_string(), "invalid", "data.slot: expected string");
            const auto slot_id = command.at("slot").get<std::string>();
            uint32_t index = 0;
            const auto &slot = *data_slot(d, slot_id, index);
            const auto value =
                wirescape::document::complete_io_slot(m.at("module").get<std::string>(), slot_id, command.at("value"));
            std::vector<uint8_t> packed;
            std::string error;
            if (!ws::data_layout::pack_data_slot(slot, value, ws::data_layout::DataLoad::Edit, packed, error, nullptr,
                                                 app_engine_data_validator(catalogue.get(), d)))
                throw Refusal{"invalid", error};
            const auto result = app_engine_native(live.get()).set_data_packed(id, index, packed);
            need(result != WS2_CAPACITY, "busy", "Data queue full");
            need(result != WS2_INVALID, "invalid", "Invalid data slot");
            need(result == WS2_OK, "unavailable", "Data slot unavailable");
            if (!m.contains("data") || !m["data"].is_object()) m["data"] = Json::object();
            m["data"][slot_id] = value;
            return nullptr;
        }
        // Replace semantics, at most 8 instances (Session, ENGINE_PROTOCOL subscribeReadouts).
        if (type == "subscribeReadouts") {
            const auto &ids = command.at("moduleIds");
            need(ids.is_array(), "invalid", "Invalid moduleIds");
            need(ids.size() <= 8, "limit", "At most 8 readout subscriptions");
            std::set<uint32_t> next;
            for (const auto &id : ids) {
                const auto module = integer(id);
                node(patch, module); // not-found for an unknown instance
                next.insert(module);
            }
            readouts.swap(next);
            return nullptr;
        }
        if (type == "setParam") {
            auto id = integer(command.at("moduleId"));
            auto &m = node(patch, id);
            auto *d = descriptor(m);
            auto name = command.at("paramId").get<std::string>();
            auto *p = parameter(d, name);
            float value = float(number(command.at("value"), p->minimum, p->maximum));
            ws2_event e{};
            e.struct_size = sizeof(e);
            e.type = WS2_PARAM;
            e.index = uint32_t(p - d->params);
            e.value = value;
            need(app_engine_native(live.get())
                         .enqueue(0, id, WS2_DIRECT_PORT, e, 0, wirescape::engine2::Timing::Immediate) == WS2_OK,
                 "busy", "Event queue full");
            m["parameters"][name] = value;
            return nullptr;
        }
        if (type == "setModAmount") {
            // identity() is an array key; the module and port names come from the command.
            const auto &connection = command.at("connection");
            const auto key = identity(connection);
            auto &cables = patch.at("connections");
            auto found = std::find_if(cables.begin(), cables.end(),
                                      [&](const Json &cable) { return identity(cable) == key; });
            need(found != cables.end(), "not-found", "No such connection");
            need(found->at("kind") == "modulation");
            const auto from = integer(connection.at("from").at("module"));
            const auto to = integer(connection.at("to").at("module"));
            const auto amount = number(command.at("amount"), -1, 1);
            auto &engine = app_engine_native(live.get());
            auto *source = engine.descriptor(from);
            auto *destination = engine.descriptor(to);
            need(source && destination, "not-found", "No such module");
            auto *out = port(source, connection.at("from").at("port").get<std::string>(), true);
            auto *param = parameter(destination, connection.at("to").at("port").get<std::string>());
            const auto result = engine.set_mod_amount(from, uint32_t(out - source->outputs), to,
                                                      uint32_t(param - destination->params), float(amount));
            need(result != WS2_CAPACITY, "busy", "Event queue full");
            need(result == WS2_OK, "unavailable", "Modulation edge unavailable");
            (*found)["amount"] = amount;
            return nullptr;
        }
        if (type == "applyGraph") {
            // A whole document, validated like loadGraph, in the same module-ID namespace and
            // through the live replan: unchanged modules keep their instances (ENGINE_PROTOCOL).
            const Json before = patch;
            const bool live_path = retune(command.at("patch")) || commit(command.at("patch"), true);
            const auto t = Clock::now();
            auto result = reconcile(before, live_path);
            profile.reconcile = ms_since(t);
            return result;
        }
        // Edits keep the committed output routes, as the sidecar does; only removeModule
        // drops the removed module's routes (and re-derives them when none are left).
        Json candidate = patch;
        if (type == "addModule") {
            auto id = integer(command.at("moduleId"));
            Json module = {{"id", id}, {"module", command.at("moduleType")}};
            if (command.contains("params")) module["parameters"] = command.at("params");
            candidate["modules"].push_back(module);
        } else if (type == "removeModule") {
            auto id = integer(command.at("moduleId"));
            node(candidate, id);
            auto &modules = candidate["modules"];
            modules.erase(std::remove_if(modules.begin(), modules.end(), [&](const Json &m) { return m["id"] == id; }),
                          modules.end());
            auto &cables = candidate["connections"];
            cables.erase(
                std::remove_if(cables.begin(), cables.end(),
                               [&](const Json &c) { return c["from"]["module"] == id || c["to"]["module"] == id; }),
                cables.end());
            if (patch.contains("outputs")) {
                Json outputs = Json::array();
                for (const auto &o : patch["outputs"])
                    if (o["module"] != id) outputs.push_back(o);
                if (!outputs.empty()) candidate["outputs"] = outputs;
                else candidate.erase("outputs");
            }
        } else if (type == "connect" || type == "disconnect") {
            auto connection = command.at("connection");
            need(connection.is_object());
            auto &cables = candidate["connections"];
            auto found = std::find_if(cables.begin(), cables.end(),
                                      [&](const Json &c) { return identity(c) == identity(connection); });
            if (type == "connect") {
                need(found == cables.end(), "duplicate", "Connection exists");
                cables.push_back(connection);
            } else {
                need(found != cables.end(), "not-found", "No such connection");
                cables.erase(found);
            }
        } else throw Refusal{"invalid", "Not available in the web demo"};
        commit(std::move(candidate), true);
        return nullptr;
    }
    void render(uint32_t frames) {
        float *rows[] = {left, right};
        std::fill(left, left + frames, 0.f);
        std::fill(right, right + frames, 0.f);
        if (live && app_engine_render_channels(live.get(), rows, 2, frames) != WS2_OK) {
            std::fill(left, left + frames, 0.f);
            std::fill(right, right + frames, 0.f);
        }
        // Every event output is also copied to a queue for an outside dispatcher, which a web page
        // doesn't have. Empty it, as the desktop app does: once its 256 places are taken the engine
        // refuses new notes, and a Groove goes silent.
        if (live) {
            wirescape::engine2::Outgoing discarded;
            while (app_engine_native(live.get()).pop_egress(discarded)) {}
        }
        if (fade && old) {
            float *prior[] = {scratch_l, scratch_r};
            if (app_engine_render_channels(old.get(), prior, 2, frames) != WS2_OK) {
                std::fill(scratch_l, scratch_l + frames, 0.f);
                std::fill(scratch_r, scratch_r + frames, 0.f);
            }
            for (uint32_t i = 0; i < frames; ++i) {
                float g = fade ? float(fade) / float(kFadeFrames) : 0.f;
                left[i] = left[i] * (1.f - g) + scratch_l[i] * g;
                right[i] = right[i] * (1.f - g) + scratch_r[i] * g;
                if (fade) --fade;
            }
        }
        if (!fade) old.reset();
        float p = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            if (!std::isfinite(left[i])) left[i] = 0;
            if (!std::isfinite(right[i])) right[i] = 0;
            p = std::max(p, std::max(std::fabs(left[i]), std::fabs(right[i])));
        }
        peak = p;
        this->frames = frames;
        // Output level and the desktop's soft safety limiter (host/audio/callback_render.h): a linear
        // ramp from the last block's gain to the target, bit-exact below -1 dBFS at unity.
        const float from = gain, to = gain_target;
        const float step = (to - from) / float(std::max<uint32_t>(frames, 1));
        for (uint32_t i = 0; i < frames; ++i) {
            const float g = step != 0.f ? from + step * float(i + 1) : to;
            left[i] = ws_output_sample(left[i] * g);
            right[i] = ws_output_sample(right[i] * g);
        }
        gain = to;
    }
};
Web *web = nullptr;

Json catalogue_json(AppEngine *engine) {
    auto result = Json::array();
    const char *hints[] = {"any",  "audio",   "pitch",    "cv_bi",   "cv_uni",
                           "gate", "trigger", "ev_notes", "ev_midi", "ev_message"};
    for (uint32_t i = 0; i < app_engine_module_count(engine); ++i) {
        const auto *d = app_engine_module(engine, i);
        if (!d || !web_module(d->id)) continue;
        Json ports = Json::array(), params = Json::array();
        for (bool output : {false, true}) {
            auto *p = output ? d->outputs : d->inputs;
            auto n = output ? d->output_count : d->input_count;
            for (uint32_t j = 0; j < n; ++j)
                ports.push_back({{"id", p[j].id},
                                 {"name", p[j].name},
                                 {"direction", output ? "output" : "input"},
                                 {"kind", p[j].kind == WS2_EVENT ? "event" : "signal"},
                                 {"hint", hints[std::min(p[j].hint, 9u)]},
                                 {"poly", p[j].poly == WS2_SUM     ? "sum"
                                          : p[j].poly == WS2_FIRST ? "first"
                                                                   : "poly"},
                                 {"stereo_pair", p[j].stereo_pair ? Json(p[j].stereo_pair) : Json(nullptr)}});
        }
        for (uint32_t j = 0; j < d->param_count; ++j) {
            auto &p = d->params[j];
            Json value = {{"id", p.id},
                          {"name", p.name},
                          {"minimum", p.minimum},
                          {"maximum", p.maximum},
                          {"default", p.initial},
                          {"unit", p.unit ? p.unit : ""},
                          {"taper", p.taper == WS2_LOG   ? "log"
                                    : p.taper == WS2_EXP ? "exp"
                                                         : "linear"},
                          {"step", p.step},
                          {"decimals", p.decimals},
                          {"modulatable", bool(p.flags & WS2_MODULATABLE)}};
            if (p.option_count) {
                value["choices"] = Json::array();
                for (uint32_t k = 0; k < p.option_count; ++k) value["choices"].push_back(p.options[k]);
            }
            params.push_back(value);
        }
        Json entry = {{"id", d->id}, {"name", d->name}, {"category", wirescape_sidecar_category(d->id)}, {"ports", ports}, {"parameters", params}};
        // A100 (Session catalogue): declared data slots, so Studio sends setData.
        if (d->struct_size >= offsetof(ws2_descriptor, data_slots) + sizeof(d->data_slots) && d->data_slots &&
            d->data_slot_count) {
            Json slots = Json::array();
            for (uint32_t slot = 0; slot < d->data_slot_count; ++slot) slots.push_back(d->data_slots[slot].id);
            entry["data_slots"] = std::move(slots);
        }
        if (auto table = wirescape::document::telemetry::readout_catalogue(d); !table.empty())
            entry["readouts"] = std::move(table);
        result.push_back(std::move(entry));
    }
    // What this engine implements beyond the bridge's own list; WebBridge advertises it in
    // hello.capabilities, so an older wasm never claims applyGraph or telemetry.readouts.
    return {{"modules", result}, {"capabilities", Json::array({"applyGraph", "telemetry.readouts", "transport", "outputGain"})}};
}
} // namespace

extern "C" {
int wsw_init(double sample_rate) {
    if (web) return 1;
    if (!(sample_rate >= 8000 && sample_rate <= 192000)) return 0;
    auto *w = new Web();
    w->rate = sample_rate;
    w->config = {};
    w->config.sample_rate = sample_rate;
    w->config.max_block = 128;
    w->config.max_nodes = 64;
    w->config.event_budget = 2048;
    w->config.inline_adoption = true; // commands run between renders on the worklet thread
    w->config.prepare_once = true;    // each module is prepared once per build, not twice
    w->catalogue.reset(app_engine_create(&w->config));
    if (!w->catalogue) {
        delete w;
        return 0;
    }
    web = w;
    return 1;
}
const char *wsw_catalogue() {
    if (!web) return "";
    web->reply = catalogue_json(web->catalogue.get()).dump();
    return web->reply.c_str();
}
const char *wsw_command(const char *json) {
    if (!web) return "{\"ok\":false,\"code\":\"unavailable\",\"message\":\"Engine not started\"}";
    Json reply;
    try {
        auto command = Json::parse(json ? json : "");
        auto result = web->apply(command);
        reply = {{"ok", true}};
        if (!result.is_null()) reply["result"] = std::move(result);
    } catch (const Refusal &r) {
        reply = {{"ok", false}, {"code", r.code}, {"message", r.message}};
    } catch (const std::exception &) {
        reply = {{"ok", false}, {"code", "invalid"}, {"message", "Malformed command"}};
    }
    reply["gen"] = std::to_string(web->generation);
    web->reply = reply.dump();
    return web->reply.c_str();
}
const char *wsw_telemetry() {
    if (!web) return "{}";
    web->settle();
    Json meters = Json::object(), scope = Json::object(), outputs = Json::object();
    if (web->live && web->patch.contains("outputs") && !web->patch["outputs"].empty()) {
        // Every essentials.output reports its own bus channel(s), as Session::telemetry: one Output
        // feeding both sides gives [L,R]; a per-side Output gives [peak,peak] of its channel.
        std::map<uint32_t, std::array<float, 2>> levels;
        std::map<uint32_t, std::array<bool, 2>> seen;
        for (const auto &route : web->patch["outputs"]) {
            if (route.value("port", "") != "audio" || !route.contains("module") || !route.contains("bus_channel"))
                continue;
            const auto id = integer(route["module"]);
            const auto found = std::find_if(web->patch["modules"].begin(), web->patch["modules"].end(),
                                            [&](const Json &m) { return m.at("id") == id; });
            if (found == web->patch["modules"].end() || found->value("module", "") != "essentials.output") continue;
            const auto channel = integer(route["bus_channel"], 0, 15);
            const float level = app_engine_channel_peak(web->live.get(), channel);
            auto &l = levels[id];
            auto &s = seen[id];
            if (channel == 1) l[1] = level, s[1] = true;
            else if (channel == 0) l[0] = level, s[0] = true;
            else l[0] = std::max(l[0], level), s[0] = true;
        }
        for (const auto &[id, l] : levels) {
            const auto &s = seen[id];
            meters[std::to_string(id)] = Json::array({s[0] ? l[0] : l[1], s[1] ? l[1] : l[0]});
        }
        // A 64-point view of the last block for the first Output module's scope.
        auto id = std::to_string(integer(web->patch["outputs"][0]["module"]));
        Json points = Json::array();
        uint32_t n = std::max<uint32_t>(web->frames, 1);
        for (uint32_t i = 0; i < 64; ++i) points.push_back(web->left[std::min(n - 1, i * n / 64)]);
        scope[id] = points;
    }
    if (web->live) {
        // Last sample of each cabled output, keyed moduleId:portId, for the "carrying signal" cable look.
        auto &engine = app_engine_native(web->live.get());
        uint32_t last = web->frames ? web->frames - 1 : 0;
        for (const auto &c : web->patch["connections"]) {
            auto module = integer(c.at("from").at("module"));
            auto name = c.at("from").at("port").get<std::string>();
            auto key = std::to_string(module) + ":" + name;
            if (outputs.contains(key)) continue;
            auto *d = engine.descriptor(module);
            if (!d) continue;
            for (uint32_t i = 0; i < d->output_count; ++i)
                if (name == d->outputs[i].id && d->outputs[i].kind == WS2_SIGNAL) {
                    float v = engine.output_sample(module, i, 0, last);
                    outputs[key] = std::isfinite(v) ? std::max(-1.f, std::min(1.f, v)) : 0.f;
                }
        }
    }
    auto snapshot = web->telemetry.sample(web->live.get(), &web->readouts);
    Json result = {{"meters", meters}, {"scope", scope}, {"outputs", outputs}, {"heldNotes", Json(web->held)}};
    result.update(snapshot); // Complete render-backed maps; never reuse the previous graph.
    web->reply = result.dump();
    return web->reply.c_str();
}
#ifdef WIRESCAPE_SOUND_FIELD_ASSET
int16_t *wsw_recordings() { return sound_field::kAssetSamples; }
uint32_t wsw_recordings_bytes() { return sound_field::kAssetSampleCount * 2; }
#else
int16_t *wsw_recordings() { return nullptr; }
uint32_t wsw_recordings_bytes() { return 0; }
#endif
// Retired-tail cleanup without building telemetry (the page is hidden and draws none).
void wsw_settle() {
    if (web) web->settle();
}
// The graph generation of the last reply, so the worklet labels telemetry without parsing replies.
double wsw_generation() { return web ? double(web->generation) : 0; }
// The status fields only the engine knows (Session::status): transport and output level.
const char *wsw_status() {
    if (!web) return "{}";
    Json status = Json::object();
    if (web->live)
        status["transport"] = {
            {"bpm", web->transport.bpm}, {"playing", web->transport.playing}, {"beat", web->transport_beat()}};
    if (web->gain_db != 0) status["outputGainDb"] = web->gain_db; // absent = 0 dB, as on desktop
    web->reply = status.dump();
    return web->reply.c_str();
}
float *wsw_render(uint32_t frames) {
    if (!web || frames > kMaxFrames) return nullptr;
    web->render(frames);
    return web->left;
}
float *wsw_right() { return web ? web->right : nullptr; }
int wsw_midi(uint32_t source, uint32_t bytes, uint32_t size) { return web ? web->midi(source, bytes, size) : 0; }
float wsw_peak() { return web ? web->peak : 0.f; }
char *wsw_alloc(uint32_t bytes) { return static_cast<char *>(::operator new(bytes, std::nothrow)); }
void wsw_free(char *p) { ::operator delete(p); }
#ifndef __EMSCRIPTEN__
void wsw_shutdown() {
    delete web;
    web = nullptr;
}
AppEngine *wsw_live_engine() { return web ? web->live.get() : nullptr; }
const double *wsw_profile() { return web ? &web->profile.execution : nullptr; }
void wsw_reuse_prepared(bool on) {
    if (web) web->reuse_prepared = on;
}
#endif
}

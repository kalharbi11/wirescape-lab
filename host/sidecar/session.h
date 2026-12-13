// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../../engine/control/osc_out_host.h"
#include "../document/telemetry_taps.h"
#include "../audio/engine_slot.h"
#include "../audio/portaudio_service.h"
#include "devices.h"
#include "deferred_config.h"
#include "midi_host.h"
#include "scripted_backend.h"
#include "null_sink_capture.h"
#include "osc_host.h"
#include <array>
#include <chrono>
#include <optional>
#include <map>
#include <set>
namespace wirescape::sidecar {
struct Options {
    bool audio = false, midi = false, lan = false, null_audio = false, bench_summary = false;
    bool asio_diagnose = false; // #1353: print the ASIO load report and exit (needs --confirm-audio)
    bool scripted_midi = false; // explicit test-only flag, requires null audio + settings path
    bool test_readout_module = false; // test-only: register test.readouts (0029 J3), requires null audio
    std::string device, settings = "user_data/settings.json", directory;
    std::string capture_null_sink; // empty: no capture (unchanged behaviour)
    uint32_t rate = 48000, block = 256;
    uint32_t output_channels = 2; // live device channels 2..16; ignored by --null-audio
    uint16_t control_osc_port = 0;
    bool control_osc_lan = false;
};
// The sink thread is the sole writer. Read only after it has joined.
struct RenderHistogram {
    std::array<uint64_t, 201> bins{}; // 0..199%, plus >=200%
    uint64_t blocks = 0, overruns = 0, faults = 0, previous_faults = 0;
    double max_percent = 0;
    uint64_t overrun_render_count = 0, overrun_wake_count = 0;
    double overrun_render_max_us = 0, overrun_wake_max_us = 0;

    // Sample the existing Engine2 render-fault meter on the sink thread.
    // A replan may reset the engine counter; retain all observed deltas.
    void observe_faults(uint64_t current) noexcept {
        faults += current >= previous_faults ? current - previous_faults : current;
        previous_faults = current;
    }
    void record(double percent, bool late) noexcept {
        ++bins[static_cast<size_t>(percent >= 200 ? 200 : percent)];
        ++blocks;
        if (late) ++overruns;
        if (percent > max_percent) max_percent = percent;
    }
    // Reporting only: lateness still means completion past the absolute deadline.
    // Both causes can contribute to the same overrun; counts are not exclusive.
    void record_timing(double percent, std::chrono::steady_clock::time_point before,
                       std::chrono::steady_clock::time_point after, std::chrono::steady_clock::time_point start,
                       std::chrono::steady_clock::time_point deadline) noexcept {
        const bool late = after > deadline;
        record(percent, late);
        if (!late) return;
        const double render_us = std::chrono::duration<double, std::micro>(after - before).count();
        const double wake_us = std::chrono::duration<double, std::micro>(before - start).count();
        if (render_us > overrun_render_max_us) overrun_render_max_us = render_us;
        if (wake_us > overrun_wake_max_us) overrun_wake_max_us = wake_us;
        if (after - before > deadline - start) ++overrun_render_count;
        if (before > start) ++overrun_wake_count;
    }
    uint32_t percentile(uint32_t pct) const noexcept {
        if (!blocks) return 0;
        uint64_t rank = (blocks - 1) * pct / 100 + 1;
        for (size_t i = 0; i < bins.size(); ++i) {
            if (rank <= bins[i]) return static_cast<uint32_t>(i);
            rank -= bins[i];
        }
        return 200;
    }
};
class Session {
    Options options_;
    engine2::Config config_;
    audio::EngineOwner catalogue_, engine_;
    AppEngine *active_ = nullptr;
    // Per 100 ms poll: 4096 pops (each pop itself bounded) outpaces both 256-slot rings.
    static constexpr uint32_t kEgressDrainPerPoll = 4096;
    void drain_egress() noexcept;
    std::unique_ptr<audio::Stream> stream_;
    ObservedMidi *observer_ = nullptr;
    midi::ScriptedBackend *scripted_midi_ = nullptr; // borrowed from injected ObservedMidi
    std::chrono::steady_clock::time_point scripted_started_{};
    bool scripted_started_enabled_ = false;
    bool scripted_controller_pending_ = false; // test-only subscription witness
    std::unique_ptr<monitor::Capture> monitor_;
    std::unique_ptr<midi::Host> midi_;
    std::unique_ptr<osc::Host> osc_;
    std::unique_ptr<osc::OutHost> osc_out_;
    Json patch_, preferences_ = Json::object(), audio_devices_, midi_devices_;
    Json unavailable_audio_drivers_ = Json::array(); // optional, control-thread ASIO diagnostics
    std::string token_, device_, audio_state_ = "no-device", audio_reason_, audio_error_;
    double output_gain_db_ = 0;    // live output level (capability outputGain), mirrored in ws_output_gain_target
    uint32_t requested_block_ = 0; // user's block while an ASIO driver forces another; 0 = none
    uint64_t generation_ = 0, tick_ = 0;
    uint64_t osc_filter_generation_ = 0; // control-owned; each worker captures an immutable copy
    std::set<uint32_t> used_ids_;
    // A78: latest refused config per blocked live module, never a stale graph.
    uint64_t next_defer_id_ = 0;
    bool client_deferred_ = false, client_hello_seen_ = false, client_render_liveness_ = false;
    std::map<uint32_t, PendingConfig> pending_configs_;
    Json config_events_ = Json::array();
    Json config_event(uint32_t, const PendingConfig &, const char *, uint64_t) const;
    bool retry_config(std::chrono::steady_clock::time_point);
    document::telemetry::Sampler telemetry_;
    // subscribeReadouts (0029 section 5, A166 9.1): control-thread filter of the telemetry
    // push only; never changes taps or render. Cleared by loadGraph.
    std::set<uint32_t> readout_subscription_;
    std::array<bool, 128> keyboard_{};
    std::mutex sink_mutex_;
    std::condition_variable sink_wake_;
    std::thread sink_;
#ifdef _WIN32
    // Control-owned manual-reset event: interrupts the sink's kernel timer
    // before join; never closed while the render thread may still wait on it.
    void *sink_stop_event_ = nullptr;
#endif
    std::atomic<bool> stop_sink_{false}, sink_rendering_{false};
    audio::EngineSlot sink_slot_; // null-sink twin of the PortAudio callback handoff
    std::atomic<double> cpu_{0};
    std::atomic<uint64_t> dropouts_{0};
    // Session lifetime total (null sink plus retired device streams); only
    // the sink or quiescent control owner increments it, never a reset.
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> rendered_blocks_{0}, sink_last_completed_ns_{0};
    RenderHistogram bench_; // only sink thread records; joined before shutdown reads
    NullSinkCapture capture_; // opened before, written only by, closed after the sink thread
    CaptureMarks marks_;      // <capture>.marks; control thread only (reply())
    bool capture_reported_ = false;
    bool bench_reported_ = false;
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point audio_retry_{};
    // Last cold audio enumeration (no open stream). A cold PortAudio init enumerates every
    // host API on the command thread, so it runs at most every kColdEnumeration.
    std::optional<std::chrono::steady_clock::time_point> cold_enumeration_;
    std::chrono::milliseconds audio_backoff_{100};
    // Workshop automatic output (settings audio.autoOutput: true, no --device; output_preference.h).
    bool auto_output_ = false;
    bool manual_output_ = false;          // a selectAudioDevice this session pins its choice until restart
    bool auto_rescan_ = false;            // a better output appeared: reopen through the policy
    std::set<std::string> auto_skip_;     // automatic picks that failed to open; cleared when outputs change
    std::vector<std::string> auto_names_; // last plain output names (audio::output_names)
    std::chrono::steady_clock::time_point auto_names_due_{};
    // Resources travel with the stopped engine; destroy the graph before its host buses.
    // TR1h (0008): the control side's record of the last transport it sent to
    // the active engine. Render owns the real bpm/playing/beat (K2); status
    // estimates the beat from this anchor and the engine's rendered frame count.
    struct TransportAnchor {
        double bpm = 120, beat = 0, rate = 48000;
        bool playing = true;
        uint64_t frame = 0; // active engine frame at which the anchor was sent
    };
    TransportAnchor transport_;
    double transport_beat() const noexcept;
    Json transport_status() const;
    // Locates a prepared replacement at the current beat (0008 decision 5).
    TransportAnchor carry_transport(AppEngine *next, double rate) const;
    struct StoppedGraph {
        document::telemetry::Sampler telemetry;
        std::unique_ptr<osc::OutHost> out;
        audio::EngineOwner engine{nullptr, app_engine_destroy};
        TransportAnchor transport;
    };
    StoppedGraph prepare_stopped_graph(const engine2::Config &, Json *fresh);
    void swap_stopped_graph(StoppedGraph &) noexcept;
    void start_audio(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now(),
                     StoppedGraph *rollback = nullptr, Json *fresh = nullptr);
    bool poll_audio(std::chrono::steady_clock::time_point, bool enumerated);
    void open_at_driver_block(int64_t frames, StoppedGraph *rollback, Json *fresh);
    void stop_audio();
    // Control-owned startup/enumeration backoff; worker recovery uses its own
    // bounded retry clock and publishes only an atomic health observation.
    const char *midi_retry_error_ = nullptr;
    std::chrono::steady_clock::time_point midi_retry_{};
    std::chrono::milliseconds midi_backoff_{100};
    void midi_failed(const char *, std::chrono::steady_clock::time_point) noexcept;
    void midi_recovered() noexcept;
    bool stop_midi(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) noexcept;
    void start_midi(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now(),
                    bool strict = false);
    osc::ControllerObserver controller_observer(uint64_t route_generation) noexcept;
    void start_osc();
    void persist();
    bool refresh_devices(bool audio = true, bool probe_rates = true, const std::string &target = {});
    Json execution(Json);
    bool commit(Json, bool, std::optional<uint32_t> retry_id = std::nullopt,
                bool explicit_graph = false); // true: live replan; false: D5 replacement
    Json reconcile_graph(const Json &before, bool live);
    Json apply(const Json &);
    Json audio_status() const;
    Json midi_status() const;
    Json base() const;

  public:
    explicit Session(Options, std::unique_ptr<midi::Backend> injected_midi = {});
    ~Session();
    void shutdown();
    // Begin rendering only after the hello handshake is flushed.
    void start(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
    Json hello() const;
    Json reply(const Request &);
    Json status() const;
    Json controller(); // control-only; called only with a free writer slot
    Json telemetry();
    Json devices();
    Json take_config_events();
    bool poll(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
};
Options parse_options(int, char **);
} // namespace wirescape::sidecar


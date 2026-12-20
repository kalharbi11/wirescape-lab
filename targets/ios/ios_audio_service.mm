// SPDX-License-Identifier: GPL-3.0-only
// iOS implementation of the audio service boundary (host/audio/portaudio_service.h), selected at link time
// instead of portaudio_service.cpp. One RemoteIO unit; iOS owns routing, so Studio sees one output.
#include "../../host/audio/portaudio_service.h"
#include "../../host/audio/callback_render.h"
#include "../../host/audio/engine_slot.h"
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include <iostream>
namespace wirescape::audio {
std::vector<std::string> output_names() { return {}; }
std::vector<std::string> installed_asio_drivers() { return {}; }
std::vector<Device> devices(const std::string &, const DeviceQuery &) {
    // The id stays the same when the route changes, so a saved choice never goes missing.
    Device d;
    d.name = "iPhone output";
    d.host_api = d.backend = "iOS";
    d.id = device_ids({{d.name, d.host_api}})[0];
    d.index = 0;
    d.is_default = true;
    d.sample_rates = {44100, 48000};
    d.default_sample_rate = 48000;
    return {d};
}
namespace {
struct Context {
    EngineOwner engine{nullptr, app_engine_destroy};
    std::function<void()> stop_producers;
    EngineSlot slot;
    AppEngine *live = nullptr;
    std::vector<float> scratch;
    uint32_t block = 0;
    double rate = 0;
    CallbackMetrics metrics;
    std::atomic<uint64_t> faults{0}, rendered_blocks{0}, last_completed_ns{0};
    bool faulted = false; // render thread only: silence after a fault, as PortAudio's paAbort
};
void check(OSStatus status, const char *what) {
    if (status != noErr) throw std::runtime_error(std::string(what) + " failed (" + std::to_string(status) + ")");
}
// The host asks for any frame count (up to 4096 with the screen locked); the engine renders at most `block`
// at a time, so one callback renders several slices.
OSStatus render(void *data, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 frames,
                AudioBufferList *buffers) {
    auto &c = *static_cast<Context *>(data);
    auto *out = static_cast<float *>(buffers->mBuffers[0].mData);
    const auto begin = app_engine_clock_ns();
    for (UInt32 done = 0; done < frames;) {
        const uint32_t n = std::min<uint32_t>(frames - done, c.block);
        float *slice = out + size_t{done} * 2;
        c.live = c.slot.adopt(c.live);
        if (!c.faulted) {
            const uint64_t at = begin + uint64_t(double(done) * 1e9 / c.rate);
            if (render_callback_block(c.live, c.scratch.data(), c.block, slice, n, at, c.faults)) {
                c.rendered_blocks.fetch_add(1, std::memory_order_relaxed);
                c.last_completed_ns.store(app_engine_clock_ns(), std::memory_order_release);
            } else c.faulted = true;
        }
        if (c.faulted) std::fill_n(slice, size_t{n} * 2, 0.f);
        done += n;
    }
    const auto elapsed = app_engine_clock_ns() - begin;
    c.metrics.publish(elapsed, frames, c.rate, double(elapsed) * c.rate > double(frames) * 1e9);
    return noErr;
}
} // namespace
struct Stream::Impl {
    std::unique_ptr<Context> context = std::make_unique<Context>();
    AudioUnit unit = nullptr;
    uint32_t frames;
    uint64_t started_ns = 0, retired_dropouts = 0, retired_blocks = 0;
    Impl(EngineOwner &engine, double rate, uint32_t block, std::function<void()> producers) : frames(block) {
        auto &c = *context;
        c.block = block;
        c.rate = rate;
        c.scratch.resize(size_t{block} * 2);
        @autoreleasepool {
            AVAudioSession *session = AVAudioSession.sharedInstance;
            NSError *error = nil;
            [session setCategory:AVAudioSessionCategoryPlayback
                            mode:AVAudioSessionModeDefault
                         options:AVAudioSessionCategoryOptionMixWithOthers
                           error:&error];
            [session setPreferredSampleRate:rate error:nil];
            [session setPreferredIOBufferDuration:double(block) / rate error:nil];
            if (![session setActive:YES error:&error])
                throw std::runtime_error(std::string("Audio session: ") + error.localizedDescription.UTF8String);
            const char *route = session.currentRoute.outputs.firstObject.portName.UTF8String;
            std::cerr << "ios-audio session rate=" << session.sampleRate
                      << " buffer=" << session.IOBufferDuration * session.sampleRate
                      << " frames, latency_ms=" << session.outputLatency * 1000 << " route=" << (route ? route : "none")
                      << std::endl;
        }
        try {
            AudioComponentDescription wanted{kAudioUnitType_Output, kAudioUnitSubType_RemoteIO,
                                             kAudioUnitManufacturer_Apple, 0, 0};
            AudioComponent component = AudioComponentFindNext(nullptr, &wanted);
            if (!component) throw std::runtime_error("No RemoteIO unit");
            check(AudioComponentInstanceNew(component, &unit), "RemoteIO create");
            // The unit converts when the route runs at another rate, so the engine keeps its own.
            AudioStreamBasicDescription format{rate, kAudioFormatLinearPCM,
                                               kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 8, 1, 8, 2, 32, 0};
            check(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format,
                                       sizeof(format)), "RemoteIO format");
            UInt32 most = 4096;
            check(AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0,
                                       &most, sizeof(most)), "RemoteIO frames");
            AURenderCallbackStruct callback{render, &c};
            check(AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0,
                                       &callback, sizeof(callback)), "RemoteIO callback");
            check(AudioUnitInitialize(unit), "RemoteIO initialize");
            c.engine = std::move(engine);
            c.live = c.engine.get();
            c.stop_producers = std::move(producers);
            started_ns = app_engine_clock_ns();
            check(AudioOutputUnitStart(unit), "RemoteIO start");
        } catch (...) {
            dispose();
            if (c.engine) engine = std::move(c.engine);
            throw;
        }
    }
    void dispose() noexcept {
        if (!unit) return;
        AudioOutputUnitStop(unit);
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        unit = nullptr;
    }
    EngineOwner retire() {
        if (!context) return EngineOwner(nullptr, app_engine_destroy);
        if (context->stop_producers) context->stop_producers();
        dispose();
        retired_dropouts = context->metrics.underflows.load(std::memory_order_relaxed);
        retired_blocks = context->rendered_blocks.load(std::memory_order_relaxed);
        auto owner = std::move(context->engine);
        context.reset();
        return owner;
    }
    ~Impl() { retire(); }
};
Stream::Stream(EngineOwner &engine, const StreamSelection &, double rate, uint32_t block,
               std::function<void()> producers, bool)
    : impl_(std::make_unique<Impl>(engine, rate, block, std::move(producers))) {}
Stream::~Stream() = default;
EngineOwner Stream::stop() { return impl_->retire(); }
bool Stream::exchange(EngineOwner &next, std::chrono::steady_clock::time_point deadline) {
    auto *c = impl_->context.get();
    if (!c || !next || !impl_->unit || !c->slot.offer(next.get(), deadline)) return false;
    std::swap(c->engine, next);
    return true;
}
bool Stream::running() const {
    UInt32 on = 0, size = sizeof(on);
    return impl_->unit && AudioUnitGetProperty(impl_->unit, kAudioOutputUnitProperty_IsRunning,
                                               kAudioUnitScope_Global, 0, &on, &size) == noErr && on;
}
uint64_t Stream::rendered_blocks() const noexcept {
    return impl_->context ? impl_->context->rendered_blocks.load(std::memory_order_relaxed) : impl_->retired_blocks;
}
bool Stream::stalled() const {
    if (!impl_->context || !running()) return false;
    const auto last = std::max(impl_->started_ns, impl_->context->last_completed_ns.load(std::memory_order_acquire));
    const auto now = app_engine_clock_ns();
    return now >= last && now - last >= 500'000'000ULL;
}
double Stream::cpu_percent() const {
    return impl_->context ? impl_->context->metrics.read() : std::numeric_limits<double>::quiet_NaN();
}
uint64_t Stream::dropouts() const {
    return impl_->context ? impl_->context->metrics.underflows.load(std::memory_order_relaxed)
                          : impl_->retired_dropouts;
}
uint32_t Stream::buffer_frames() const noexcept { return impl_->frames; }
} // namespace wirescape::audio

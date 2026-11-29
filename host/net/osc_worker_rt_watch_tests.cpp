// SPDX-License-Identifier: GPL-3.0-only
// P1-h-osc (#865): allocation and lock watch on the OSC worker's steady-state
// per-message path (receive, decode, match, enqueue) for the OB-g7 L0 mix of
// 64 /io/load/NN addresses plus /io/seq and /io/gate, over localhost only.
// Start-up, bind and route rebuilds are outside the window: a warm-up round of
// the same patch runs first. The control thread sends prebuilt datagrams and
// then sleeps, so it neither allocates nor locks inside the window; every
// count is therefore the worker's. Counts must equal EXPECTED_* exactly. A
// nonzero expectation is a strict expected failure naming the site(s).
#include "../../sdk/examples/test_support.h"
#include "../../engine/control/osc_host.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "../osc/codec.h"
#include "osc_service.h"
#include "runtime_patch.h"
#include <nlohmann/json.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifdef WS_OSC_LOCK_WATCH
namespace {
std::atomic<bool> lock_window{false};
std::atomic<uint64_t> lock_calls{0}, trylock_calls{0};
pthread_t control_thread;
}
extern "C" int __real_pthread_mutex_lock(pthread_mutex_t *);
extern "C" int __real_pthread_mutex_trylock(pthread_mutex_t *);
extern "C" int __wrap_pthread_mutex_lock(pthread_mutex_t *mutex) {
    if (lock_window.load(std::memory_order_relaxed) && !pthread_equal(pthread_self(), control_thread))
        ++lock_calls;
    return __real_pthread_mutex_lock(mutex);
}
extern "C" int __wrap_pthread_mutex_trylock(pthread_mutex_t *mutex) {
    if (lock_window.load(std::memory_order_relaxed) && !pthread_equal(pthread_self(), control_thread))
        ++trylock_calls;
    return __real_pthread_mutex_trylock(mutex);
}
#endif

namespace {
using json = nlohmann::json;
using namespace std::chrono_literals;
// Reserve an OS-assigned port rather than colliding with another CI process.
// Host validates a nonzero configured OSC port, so release the reservation
// immediately before its loopback-only listener starts.
uint16_t loopback_port() {
    wirescape::osc::Service probe({});
    REQUIRE(probe.add({1, 0, false}) && probe.start());
    REQUIRE(probe.counters().sockets == 1);
    const auto port = probe.bound_port();
    probe.stop();
    REQUIRE(port != 0);
    return port;
}

json row(const std::string &pattern, const char *kind) {
    return {{"pattern", pattern}, {"argument", 0}, {"kind", kind},
            {"input_min", 0}, {"input_max", 1}, {"output_min", 0},
            {"output_max", 1}, {"smoothing_ms", 0}, {"timeout_ms", 0},
            {"stale", "hold"}};
}

json heavy_patch(uint16_t port) {
    json patch = {{"format", "wirescape.native.patch"}, {"version", 2}};
    patch["settings"] = {{"sample_rate", 48000}, {"max_block_frames", 128},
                         {"max_channels", 16}, {"seed", 305}};
    patch["modules"] = json::array();
    patch["connections"] = json::array();
    patch["outputs"] = json::array();
    patch["outputs"].push_back({{"module", 90}, {"port", "audio"}, {"bus_channel", 0}});
    auto add_input = [&](int id, const json &rows) {
        patch["modules"].push_back({{"id", id}, {"module", "osc.in"}, {"version", 1},
            {"config", {{"version", 1}, {"port", port}, {"lan", false}, {"rows", rows}}}});
    };
    json sentinel = json::array();
    sentinel.push_back(row("/io/seq", "cv"));
    sentinel.push_back(row("/io/gate", "gate"));
    add_input(1, sentinel);
    for (int group = 0; group < 8; ++group) {
        json rows = json::array();
        for (int i = 0; i < 8; ++i) {
            const int index = group * 8 + i;
            char address[32]{};
            std::snprintf(address, sizeof(address), "/io/load/%02d", index);
            rows.push_back(row(address, (index & 1) ? "gate" : "cv"));
        }
        add_input(10 + group, rows);
    }
    patch["modules"].push_back({{"id", 90}, {"module", "essentials.output"}, {"version", 2}});
    return patch;
}

constexpr uint64_t EXPECTED_ALLOCATIONS = 0, EXPECTED_LOCKS = 0;

struct Datagram { std::array<uint8_t, 1024> bytes{}; int size = 0; };

// Witness: the same counters must see an allocation and a lock made off the
// control thread, otherwise a zero above proves nothing.
void witness() {
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    allocation_watch::Scope allocations;
#ifdef WS_OSC_LOCK_WATCH
    control_thread = pthread_self();
    lock_calls = trylock_calls = 0;
    lock_window = true;
#endif
    std::thread([] {
        auto *p = new int(1);
        pthread_mutex_lock(&mutex);
        pthread_mutex_unlock(&mutex);
        delete p;
    }).join();
#ifdef WS_OSC_LOCK_WATCH
    lock_window = false;
    REQUIRE(lock_calls == 1);
#endif
    REQUIRE(allocations.allocations() >= 1);
}

void run() {
    witness();
    const auto port = loopback_port();
    const json patch = heavy_patch(port);
    wirescape::engine2::Config config{};
    config.sample_rate = 48000;
    config.max_block = 128;
    config.max_channels = 16;
    config.max_nodes = 64;
    config.event_budget = 2048;
    config.ring_capacity = 256;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> catalog(
        app_engine_create(&config), app_engine_destroy);
    REQUIRE(bool(catalog));
    std::string error;
    std::unique_ptr<AppEngine, decltype(&app_engine_destroy)> engine(
        wirescape::document::load_runtime_patch(patch.dump(), catalog.get(), config, error),
        app_engine_destroy);
    REQUIRE(bool(engine));
    wirescape::osc::Host host;
    host.start(engine.get(), patch.dump());
    for (const auto &route : host.states()) REQUIRE(std::string(route.state) == "listening");

    // Prebuilt datagrams: one per address of the L0 mix (64 loads, seq, gate).
    std::vector<Datagram> mix;
    auto add = [&](const std::string &address, float value) {
        wirescape::osc::Message m;
        m.address = address;
        m.count = 1;
        m.arguments[0].type = 'f';
        m.arguments[0].real = value;
        Datagram d;
        bool truncated = false;
        d.size = int(wirescape::osc::encode(m, d.bytes.data(), d.bytes.size(), truncated));
        REQUIRE(d.size > 0 && !truncated);
        mix.push_back(d);
    };
    for (int i = 0; i < 64; ++i) {
        char address[32]{};
        std::snprintf(address, sizeof(address), "/io/load/%02d", i);
        add(address, .25f + float(i) / 128.f);
    }
    add("/io/seq", .5f);
    add("/io/gate", 1.f);

    const auto sender = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(port);
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::array<float, 128> output{};
    float *channels[] = {output.data()};
    // Send the whole mix once (66 < ring 256), then pause while the worker drains it.
    auto round = [&] {
        for (const auto &d : mix) {
            REQUIRE(sendto(sender, reinterpret_cast<const char *>(d.bytes.data()), d.size, 0,
                           reinterpret_cast<sockaddr *>(&destination), sizeof(destination)) == d.size);
        }
        // Host has no allocation-free counter; a fixed pause lets the worker take
        // the datagrams. The delivered count below proves it did.
        std::this_thread::sleep_for(300ms);
    };
    auto drain = [&] {
        for (int b = 0; b < 4; ++b)
            REQUIRE(app_engine_render_live(engine.get(), channels, 1, 128, app_engine_clock_ns()) == WS2_OK);
    };
    round(); // warm-up: first sight of every address (match cache fill)
    round();
    drain();
    const auto before = host.states();

    constexpr unsigned rounds = 2;
    allocation_watch::Scope allocations;
#ifdef WS_OSC_LOCK_WATCH
    control_thread = pthread_self();
    lock_calls = trylock_calls = 0;
    lock_window = true;
#endif
    for (unsigned i = 0; i < rounds; ++i) round();
#ifdef WS_OSC_LOCK_WATCH
    lock_window = false;
#endif
    const auto alloc_count = allocations.allocations();
    uint64_t locks = 0;
#ifdef WS_OSC_LOCK_WATCH
    locks = lock_calls + trylock_calls;
#endif
    const auto after = host.states();
    host.stop();
#ifdef _WIN32
    closesocket(sender);
#else
    close(sender);
#endif
    uint64_t delivered = 0, dropped = 0;
    for (size_t i = 0; i < after.size(); ++i) {
        delivered += after[i].received - before[i].received;
        dropped += after[i].dropped - before[i].dropped;
    }
    std::fprintf(stderr, "OSC worker steady state: messages=%u delivered=%llu dropped=%llu allocations=%llu locks=%llu\n",
                 unsigned(rounds * mix.size()), (unsigned long long)delivered,
                 (unsigned long long)dropped, (unsigned long long)alloc_count, (unsigned long long)locks);
    // The measured path really ran: every message reached its route, none dropped.
    REQUIRE(delivered == rounds * mix.size());
    REQUIRE(dropped == 0);
    REQUIRE(alloc_count == EXPECTED_ALLOCATIONS);
    REQUIRE(locks == EXPECTED_LOCKS);
}
} // namespace

int main() {
    run();
    std::puts("osc_worker_rt_watch: ok");
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
#include "engine_host.h"
#include "../../host/document/runtime_patch.h"
#include "../../host/sidecar/serve.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <pthread.h>
namespace wirescape::ios {
namespace {
struct Link {
    std::mutex mutex;
    std::condition_variable ready;
    std::string input;
    size_t taken = 0;
    bool closed = false;
    std::function<void(std::string)> deliver;
};
class LinkPipe final : public sidecar::Pipe {
    std::shared_ptr<Link> link_;

  public:
    explicit LinkPipe(std::shared_ptr<Link> link) : link_(std::move(link)) {}
    std::ptrdiff_t read(char *data, size_t capacity) override {
        std::unique_lock<std::mutex> lock(link_->mutex);
        link_->ready.wait(lock, [&] { return link_->closed || link_->taken < link_->input.size(); });
        const size_t n = std::min(capacity, link_->input.size() - link_->taken);
        std::memcpy(data, link_->input.data() + link_->taken, n);
        link_->taken += n;
        if (link_->taken == link_->input.size()) {
            link_->input.clear();
            link_->taken = 0;
        }
        return std::ptrdiff_t(n);
    }
    bool write_all(const char *data, size_t length) override {
        link_->deliver(std::string(data, length - 1)); // Transport writes one whole line per call
        return true;
    }
};
} // namespace
struct EngineHost::Impl {
    std::shared_ptr<Link> link = std::make_shared<Link>();
    std::vector<std::string> arguments;
    pthread_t thread{};
    static void *run(void *self) {
        static_cast<Impl *>(self)->serve();
        return nullptr;
    }
    void serve() {
        try {
            std::vector<char *> argv;
            for (auto &a : arguments) argv.push_back(a.data());
            sidecar::Session session(sidecar::parse_options(int(argv.size()), argv.data()));
            sidecar::Transport transport(std::make_unique<LinkPipe>(link));
            transport.send(session.hello());
            transport.start();
            transport.wait_hello();
            session.start();
            sidecar::serve(session, transport);
            session.shutdown();
            transport.finish();
        } catch (const std::exception &e) {
            std::cerr << "wirescape-engine: " << e.what() << std::endl;
        }
    }
};
EngineHost::EngineHost(std::vector<std::string> arguments, std::function<void(std::string)> on_message)
    : impl_(std::make_unique<Impl>()) {
    impl_->arguments = std::move(arguments);
    impl_->link->deliver = std::move(on_message);
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 8u << 20); // iOS gives secondary threads 512 KB; desktop main has 8 MB
    pthread_create(&impl_->thread, &attributes, &Impl::run, impl_.get());
    pthread_attr_destroy(&attributes);
}
EngineHost::~EngineHost() {
    {
        std::lock_guard<std::mutex> lock(impl_->link->mutex);
        impl_->link->closed = true;
    }
    impl_->link->ready.notify_all();
    pthread_join(impl_->thread, nullptr);
}
void EngineHost::send(std::string json) {
    {
        std::lock_guard<std::mutex> lock(impl_->link->mutex);
        impl_->link->input += json;
        impl_->link->input += '\n';
    }
    impl_->link->ready.notify_all();
}
int bench(const std::vector<std::string> &patches, double seconds, unsigned block) {
    engine2::Config config{};
    config.sample_rate = 48000;
    config.max_block = block;
    config.max_nodes = 64;
    config.event_budget = 2048;
    using Owner = std::unique_ptr<AppEngine, decltype(&app_engine_destroy)>;
    Owner catalogue(app_engine_create(&config), app_engine_destroy);
    for (const auto &path : patches) {
        std::ifstream in(path, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        std::string error;
        Owner engine(document::load_runtime_patch(bytes, catalogue.get(), config, error), app_engine_destroy);
        const auto name = path.substr(path.find_last_of('/') + 1);
        if (!engine) {
            std::cerr << "bench " << name << " load-failed " << error << std::endl;
            continue;
        }
        // Hold four notes on every node that takes them, so the voices work.
        int held = 0;
        for (uint32_t node = 1; node <= 64; ++node)
            for (float key : {48.f, 55.f, 60.f, 64.f}) {
                ws2_event note{};
                note.struct_size = sizeof(note);
                note.type = WS2_NOTE_ON;
                note.source_id = 1;
                note.note_id = uint32_t(key);
                note.value = key;
                held += app_engine_enqueue(engine.get(), node, note, 0, app_engine_generation(engine.get()), nullptr) ==
                        WS2_OK;
            }
        std::vector<float> left(block), right(block);
        float *rows[2] = {left.data(), right.data()};
        const size_t blocks = size_t(seconds * 48000 / block);
        std::vector<double> percent;
        percent.reserve(blocks);
        float peak = 0;
        for (size_t i = 0; i < blocks; ++i) {
            const auto before = app_engine_clock_ns();
            const int status = app_engine_render_live(engine.get(), rows, 2, block, before);
            percent.push_back(double(app_engine_clock_ns() - before) * 48000 / block / 1e7);
            if (status != WS2_OK) {
                std::cerr << "bench " << name << " render-fault " << status << std::endl;
                break;
            }
            for (unsigned f = 0; f < block; ++f) peak = std::max(peak, std::abs(left[f]));
        }
        double sum = 0;
        for (double p : percent) sum += p;
        std::sort(percent.begin(), percent.end());
        std::cerr << "bench " << name << " notes=" << held << " block=" << block << " mean=" << sum / double(percent.size())
                  << "% p99=" << percent[percent.size() * 99 / 100] << "% max=" << percent.back()
                  << "% peak=" << peak << std::endl;
    }
    return 0;
}
} // namespace wirescape::ios

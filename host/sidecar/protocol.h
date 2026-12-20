// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <istream>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <ostream>
#include <set>
#include <thread>
namespace wirescape::sidecar {
using Json = nlohmann::json;
constexpr size_t LineLimit = 2097152, PendingLimit = 256;
struct Request {
    Json value;
    std::string error, tracked_id;
};
Json strict_json(const std::string &);
#ifndef _WIN32
// Install before starting workers; the handler only sets a lock-free flag.
void install_shutdown_signals();
#endif
// Reader never owns engine state. Writer alone serializes stdout.
// Production uses platform-native pipe handles; tests use stream-backed pipes.
// Other hosts (an app that runs the engine on one of its threads) supply their own Pipe.
class Pipe {
  public:
    virtual ~Pipe() = default;
    virtual std::ptrdiff_t read(char *, size_t) = 0; // blocks for at least one byte; 0 = closed, < 0 = failed
    virtual bool write_all(const char *, size_t) = 0;
};
class Transport {
    std::unique_ptr<Pipe> pipe_;
    std::mutex mutex_;
    std::condition_variable ready_, writable_;
    std::deque<Request> commands_;
    std::set<std::string> outstanding_;
    std::deque<Json> replies_;
    Json status_, telemetry_, controller_;
    bool controller_writing_ = false;
    bool eof_ = false, finished_ = false, writing_ = false, closing_ = false, joined_ = false, hello_written_ = false;
    std::chrono::steady_clock::time_point write_deadline_, close_deadline_;
    std::thread reader_, writer_, watchdog_;
    void read();
    void write();
    void monitor();

  public:
    Transport();
    Transport(std::istream &, std::ostream &);
    explicit Transport(std::unique_ptr<Pipe>);
    ~Transport();
    void start();
    void wait_hello();
    bool next(Request &, std::chrono::milliseconds);
    bool eof();
    void complete(const Request &);
    size_t pending();
    void send(Json, bool coalesce = false);
    // Control owner only: reserve a push only when no earlier controller push
    // is queued or in-flight. The writer can only make the slot more available.
    bool controller_available();
    void discard_controller(); // unsubscribe: discard queued, never interrupt an active write
    void finish();
};
} // namespace wirescape::sidecar

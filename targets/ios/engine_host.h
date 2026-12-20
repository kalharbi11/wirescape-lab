// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace wirescape::ios {
// The desktop engine process, on a thread. `on_message` gets one protocol JSON object per call, on a worker thread.
class EngineHost {
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    EngineHost(std::vector<std::string> arguments, std::function<void(std::string)> on_message);
    ~EngineHost();
    void send(std::string json);
};
// Renders each patch offline and prints its render load, for comparing phones. Returns a process exit code.
int bench(const std::vector<std::string> &patches, double seconds, unsigned block);
} // namespace wirescape::ios

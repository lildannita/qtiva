#pragma once

#include <atomic>

namespace qtiva::agent {
// Watchdog detects the pathological case where the AUT loads the agent
// but never enters a Qt event loop (e.g. a console tool that constructs
// QCoreApplication and returns without exec()). If the first eventFilter
// call is not observed within kTimeoutSeconds, fatal-exit the process.
class Watchdog {
public:
    static void start() noexcept;
    static void markEventLoopAlive() noexcept;

private:
    inline static std::atomic<bool> s_started_{ false };
    inline static std::atomic<bool> s_eventLoopAlive_{ false };
};
} // namespace qtiva::agent

#pragma once

#include <atomic>

namespace qtiva::agent {
class Watchdog {
public:
    static void start() noexcept;
    static void markQAppAlive() noexcept;

private:
    inline static std::atomic<bool> s_started_{ false };
    inline static std::atomic<bool> s_qAppAlive_{ false };
};
} // namespace qtiva::agent

#include "Watchdog.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace qtiva::agent {
static constexpr int kTimeoutMsec = 10000;

void Watchdog::start() noexcept
{
    // Idempotent spawn: at most one detached thread, regardless of caller
    bool expected = false;
    if (!s_started_.compare_exchange_strong(expected, true, std::memory_order_relaxed)) {
        return;
    }

    // Detached: we never join. No Qt types touched from this thread - if
    // Agent construction is broken, this watchdog must still fire
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(kTimeoutMsec));
        if (s_eventLoopAlive_.load(std::memory_order_acquire)) {
            return;
        }
        std::fprintf(stderr,
                     "[qtiva-agent] FATAL: Qt event loop not observed within %d "
                     "milliseconds of agent load. The AUT likely never calls "
                     "QCoreApplication::exec(). Aborting.\n",
                     kTimeoutMsec);
        std::fflush(stderr);
        // _Exit bypasses atexit and static destructors on purpose - we do
        // not trust global state in this failure mode
        std::_Exit(2);
    }).detach();
}

void Watchdog::markEventLoopAlive() noexcept
{
    s_eventLoopAlive_.store(true, std::memory_order_release);
}
} // namespace qtiva::agent

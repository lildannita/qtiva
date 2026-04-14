#pragma once

namespace qtiva::agent {
// RAII guard for object creation performed by the agent itself.
// While locked on the current thread, onObjectAddedHook skips the
// object - preventing internal QObjects from re-entering the agent's
// own tracking.
class AgentGuard {
public:
    AgentGuard() noexcept;
    ~AgentGuard() noexcept;

    AgentGuard(const AgentGuard &) = delete;
    AgentGuard &operator=(const AgentGuard &) = delete;

    static bool locked() noexcept;

private:
    // Using thread_local so guards on one thread do
    // not mask real objects created on another
    inline static thread_local int s_lockCount_ = 0;
};
} // namespace qtiva::agent

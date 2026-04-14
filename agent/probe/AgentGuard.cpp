#include "AgentGuard.hpp"

namespace qtiva::agent {
AgentGuard::AgentGuard() noexcept
{
    ++s_lockCount_;
}

AgentGuard::~AgentGuard() noexcept
{
    --s_lockCount_;
}

bool AgentGuard::locked() noexcept
{
    return s_lockCount_ > 0;
}
} // namespace qtiva::agent

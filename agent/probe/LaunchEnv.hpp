#pragma once

#include <QString>
#include <optional>

namespace qtiva::agent {
enum class LaunchMode {
    Record,
    Playback,
};

struct LaunchEnv {
    QString appId;
    QString ipcServerName;
    LaunchMode mode;
};

/// Synchronously try to read the agent's launch parameters from the
/// platform-specific source.
std::optional<LaunchEnv> tryReadLaunchEnv() noexcept;
} // namespace qtiva::agent

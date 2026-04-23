#pragma once

#include "cpp/Session.hpp"

namespace qtiva::playback {
class PlaybackController {
public:
    PlaybackController(core::Session session) noexcept
        : session_(std::move(session))
    {
    }
    int run() noexcept;

private:
    core::Session session_;
};
} // namespace qtiva::playback

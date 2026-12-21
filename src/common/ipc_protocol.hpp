#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdint>

namespace qtiva::ipc {
// ============================================================================
// Wire format
// ============================================================================
//   ┌──────────────────────┬──────────────────────────────────┐
//   │  4 bytes: length N   │  N bytes: JSON payload (UTF-8)   │
//   │  (big-endian uint32) │                                  │
//   └──────────────────────┴──────────────────────────────────┘

namespace protocol {

    /// Header size in bytes (uint32 big-endian payload length).
    inline constexpr int kHeaderSize = 4;

    /// Maximum allowed payload size (16 MiB, sanity guard).
    inline constexpr uint32_t kMaxPayloadSize = 16 * 1024 * 1024;

    /// Encode a JSON object into a framed message.
    inline QByteArray encode(const QJsonObject &msg) noexcept
    {
        const QByteArray payload = QJsonDocument(msg).toJson(QJsonDocument::Compact);
        const uint32_t len = static_cast<uint32_t>(payload.size());
        assert(len <= kMaxPayloadSize);

        QByteArray frame;
        frame.reserve(kHeaderSize + payload.size());

        // Big-endian uint32
        frame.append(static_cast<char>((len >> 24) & 0xFF));
        frame.append(static_cast<char>((len >> 16) & 0xFF));
        frame.append(static_cast<char>((len >> 8) & 0xFF));
        frame.append(static_cast<char>(len & 0xFF));
        frame.append(payload);
        return frame;
    }

    /// Read big-endian uint32 from raw bytes (caller guarantees at least 4 bytes).
    inline uint32_t readPayloadLength(const char *header) noexcept
    {
        return (static_cast<uint32_t>(static_cast<unsigned char>(header[0])) << 24)
               | (static_cast<uint32_t>(static_cast<unsigned char>(header[1])) << 16)
               | (static_cast<uint32_t>(static_cast<unsigned char>(header[2])) << 8)
               | static_cast<uint32_t>(static_cast<unsigned char>(header[3]));
    }

} // namespace protocol

// ============================================================================
// JSON field keys
// ============================================================================

namespace key {
    inline constexpr char kType[] = "type";
    inline constexpr char kMode[] = "mode";
    inline constexpr char kAppId[] = "app_id";
    inline constexpr char kPid[] = "pid";
    inline constexpr char kAction[] = "action";
    inline constexpr char kTargetPath[] = "target_path";
    inline constexpr char kTargetHint[] = "target_hint";
    inline constexpr char kParams[] = "params";
    inline constexpr char kElementTree[] = "element_tree";
    inline constexpr char kSelectedPath[] = "selected_path";
    inline constexpr char kProperties[] = "properties";
    inline constexpr char kName[] = "name";
    inline constexpr char kValue[] = "value";
    inline constexpr char kDisplay[] = "display";
    inline constexpr char kObjectName[] = "object_name";
    inline constexpr char kIndex[] = "index";
    inline constexpr char kParentIndex[] = "parent_index";
    inline constexpr char kPath[] = "path";
    inline constexpr char kText[] = "text";
    inline constexpr char kClassName[] = "class_name";
    inline constexpr char kAddress[] = "address";
    inline constexpr char kComment[] = "comment";
    inline constexpr char kCommented[] = "commented";
} // namespace key

// ============================================================================
// Message type constants (values of the "type" JSON field)
// ============================================================================

namespace msg {
    /// Daemon -> Agent
    inline constexpr char kDaemonHello[] = "daemon_hello";
    inline constexpr char kSetMode[] = "set_mode";
    inline constexpr char kPauseRecording[] = "pause_recording";
    inline constexpr char kResumeRecording[] = "resume_recording";
    inline constexpr char kClearVerification[] = "clear_verification";
    inline constexpr char kCloseApp[] = "close_app";
    inline constexpr char kSelectElement[] = "select_element";

    /// Agent -> Daemon
    inline constexpr char kAgentHello[] = "agent_hello";
    inline constexpr char kAgentClosing[] = "agent_closing";
    inline constexpr char kActionRecorded[] = "action_recorded";
    inline constexpr char kCommentRecorded[] = "comment_recorded";
    inline constexpr char kVerificationData[] = "verification_data";
    inline constexpr char kVerificationProperties[] = "verification_properties";
} // namespace msg

// ============================================================================
// Mode constants (values of the "mode" JSON field in SET_MODE)
// ============================================================================

namespace mode {
    inline constexpr char kRecord[] = "record";
    inline constexpr char kVerification[] = "verification";
} // namespace mode

namespace env {
#if defined(Q_OS_LINUX)
    inline constexpr char kOrigLdPreload[] = "QTIVA_ORIG_LD_PRELOAD";
    inline constexpr char kOrigLdLibraryPath[] = "QTIVA_ORIG_LD_LIBRARY_PATH";
#elif defined(Q_OS_MACOS)
    inline constexpr char kOrigDyldInsertLibs[] = "QTIVA_ORIG_DYLD_INSERT_LIBRARIES";
    inline constexpr char kOrigDyldLibraryPath[] = "QTIVA_ORIG_DYLD_LIBRARY_PATH";
    inline constexpr char kOrigDyldFrameworkPath[] = "QTIVA_ORIG_DYLD_FRAMEWORK_PATH";
#endif
    inline constexpr char kServerName[] = "QTIVA_IPC_SERVER_NAME";
    inline constexpr char kAppId[] = "QTIVA_APP_ID";
    inline constexpr char kLaunchType[] = "QTIVA_LAUNCH_MODE";
    inline constexpr char kRecordType[] = "record";
    inline constexpr char kPlaybackType[] = "playback";
} // namespace env
} // namespace qtiva::ipc

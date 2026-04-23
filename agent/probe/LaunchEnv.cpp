#include "LaunchEnv.hpp"

#include <QtGlobal>

#include "common/ipc_protocol.hpp"

#ifdef Q_OS_ANDROID
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QCoreApplication>
#include <QJniObject>
namespace {
using QtJniObject = QJniObject;
QtJniObject androidActivity() noexcept
{
    return QtJniObject(QNativeInterface::QAndroidApplication::context());
}
} // namespace
#else
#include <QAndroidJniObject>
#include <QtAndroid>
namespace {
using QtJniObject = QAndroidJniObject;
QtJniObject androidActivity() noexcept
{
    return QtAndroid::androidActivity();
}
} // namespace
#endif
#endif

namespace {
#ifdef Q_OS_ANDROID
QString readAndroidIntentString(const QString &key) noexcept
{
    auto activity = androidActivity();
    if (!activity.isValid()) {
        return {};
    }

    auto intent = activity.callObjectMethod("getIntent", "()Landroid/content/Intent;");
    if (!intent.isValid()) {
        return {};
    }

    auto jKey = QtJniObject::fromString(key);
    auto jValue = intent.callObjectMethod(
        "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;", jKey.object<jstring>());
    if (!jValue.isValid()) {
        return {};
    }
    return jValue.toString();
}
#endif

QString readKey(const char *key) noexcept
{
#if defined(Q_OS_ANDROID)
    return readAndroidIntentString(QLatin1String(key));
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_WINDOWS)
    return qEnvironmentVariable(key);
#else
    Q_UNREACHABLE();
#endif
    return {};
}

std::optional<qtiva::agent::LaunchMode> parseLaunchMode(const QString &value) noexcept
{
    if (value == QLatin1String(qtiva::ipc::env::kRecordType)) {
        return qtiva::agent::LaunchMode::Record;
    }
    if (value == QLatin1String(qtiva::ipc::env::kPlaybackType)) {
        return qtiva::agent::LaunchMode::Playback;
    }
    return std::nullopt;
}
} // namespace

namespace qtiva::agent {
std::optional<LaunchEnv> tryReadLaunchEnv() noexcept
{
    const auto appId = readKey(qtiva::ipc::env::kAppId);
    const auto serverName = readKey(qtiva::ipc::env::kServerName);
    const auto modeStr = readKey(qtiva::ipc::env::kLaunchType);

    if (appId.isEmpty() || serverName.isEmpty() || modeStr.isEmpty()) {
        return std::nullopt;
    }
    const auto mode = parseLaunchMode(modeStr);
    if (!mode.has_value()) {
        return std::nullopt;
    }
    return LaunchEnv{ appId, serverName, *mode };
}
} // namespace qtiva::agent

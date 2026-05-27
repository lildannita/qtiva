#include <QCoreApplication>
#include <QLoggingCategory>
#include <private/qhooks_p.h>

#include "Agent.hpp"
#include "AgentInitializer.hpp"
#include "Watchdog.hpp"

Q_LOGGING_CATEGORY(lcAgent, "qtiva.agent")

static void (*qtivaNextStartupHook)() = nullptr;
static void (*qtivaNextObjectAddedHook)(QObject *) = nullptr;
static void (*qtivaNextObjectRemovedHook)(QObject *) = nullptr;

extern "C" Q_DECL_EXPORT void qtivaStartupHook()
{
    qtiva::agent::Watchdog::markQAppAlive();

    qtiva::agent::Agent::startup();
    new qtiva::agent::AgentInitializer();
    if (qtivaNextStartupHook != nullptr) {
        qtivaNextStartupHook();
    }
}

extern "C" Q_DECL_EXPORT void qtivaObjectAddedHook(QObject *obj)
{
    qtiva::agent::Agent::addObject(obj, true);
    if (qtivaNextObjectAddedHook != nullptr) {
        qtivaNextObjectAddedHook(obj);
    }
}

extern "C" Q_DECL_EXPORT void qtivaObjectRemovedHook(QObject *obj)
{
    qtiva::agent::Agent::removeObject(obj);
    if (qtivaNextObjectRemovedHook != nullptr) {
        qtivaNextObjectRemovedHook(obj);
    }
}

static void qtivaInternalHooksInstall()
{
    Q_ASSERT(qtHookData[QHooks::HookDataVersion] >= 1);
    Q_ASSERT(qtHookData[QHooks::HookDataSize] >= 6);

    qtivaNextStartupHook = reinterpret_cast<QHooks::StartupCallback>(qtHookData[QHooks::Startup]);
    qtivaNextObjectAddedHook
        = reinterpret_cast<QHooks::AddQObjectCallback>(qtHookData[QHooks::AddQObject]);
    qtivaNextObjectRemovedHook
        = reinterpret_cast<QHooks::RemoveQObjectCallback>(qtHookData[QHooks::RemoveQObject]);

    qtHookData[QHooks::Startup] = reinterpret_cast<quintptr>(&qtivaStartupHook);
    qtHookData[QHooks::AddQObject] = reinterpret_cast<quintptr>(&qtivaObjectAddedHook);
    qtHookData[QHooks::RemoveQObject] = reinterpret_cast<quintptr>(&qtivaObjectRemovedHook);

    qCDebug(lcAgent) << "Qt hooks installed.";
}

static bool hooksInstalled()
{
    return qtHookData[QHooks::Startup] == reinterpret_cast<quintptr>(&qtivaStartupHook);
}

static void installHooks()
{
    if (hooksInstalled()) {
        return;
    }

    const bool qtivaDebug = qEnvironmentVariableIntValue("QTIVA_DEBUG") == 1;
    QLoggingCategory::setFilterRules(qtivaDebug ? QStringLiteral("qtiva.*=true")
                                                : QStringLiteral("qtiva.*=false"));

    qtivaInternalHooksInstall();
    qtiva::agent::Watchdog::start();
}
Q_COREAPP_STARTUP_FUNCTION(installHooks)

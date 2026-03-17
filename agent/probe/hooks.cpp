#include <QCoreApplication>
#include <QLoggingCategory>
#include <QQuickItem>
#include <QWidget>

#include <private/qhooks_p.h>
#include <iostream>

Q_LOGGING_CATEGORY(lcAgent, "qtiva.agent")

static void (*next_startupHook)() = nullptr;
static void (*next_objectAddedHook)(QObject *) = nullptr;
static void (*next_objectRemovedHook)(QObject *) = nullptr;

extern "C" Q_DECL_EXPORT void startupHook()
{
    std::cout << "Startup hook called." << std::endl;
    if (next_startupHook != nullptr) {
        next_startupHook();
    }
}

extern "C" Q_DECL_EXPORT void objectAddedHook(QObject *obj)
{
    std::cout << "AddQObject hook called: " << static_cast<void *>(obj) << std::endl;
    if (next_objectAddedHook != nullptr) {
        next_objectAddedHook(obj);
    }
}

extern "C" Q_DECL_EXPORT void objectRemovedHook(QObject *obj)
{
    std::cout << "RemoveQObject hook called: " << static_cast<void *>(obj) << std::endl;
    if (next_objectRemovedHook != nullptr) {
        next_objectRemovedHook(obj);
    }
}

static void internalHooksInstall()
{
    qCInfo(lcAgent) << "Agent loaded. Installing Qt hooks...";

    qCDebug(lcAgent) << "QtWidgets meta:" << QWidget::staticMetaObject.className();
    qCDebug(lcAgent) << "QtQuick meta:" << QQuickItem::staticMetaObject.className();

    Q_ASSERT(qtHookData[QHooks::HookDataVersion] >= 1);
    Q_ASSERT(qtHookData[QHooks::HookDataSize] >= 6);

    next_startupHook = reinterpret_cast<QHooks::StartupCallback>(qtHookData[QHooks::Startup]);
    next_objectAddedHook
        = reinterpret_cast<QHooks::AddQObjectCallback>(qtHookData[QHooks::AddQObject]);
    next_objectRemovedHook
        = reinterpret_cast<QHooks::RemoveQObjectCallback>(qtHookData[QHooks::RemoveQObject]);

    qtHookData[QHooks::Startup] = reinterpret_cast<quintptr>(&startupHook);
    qtHookData[QHooks::AddQObject] = reinterpret_cast<quintptr>(&objectAddedHook);
    qtHookData[QHooks::RemoveQObject] = reinterpret_cast<quintptr>(&objectRemovedHook);

    qCInfo(lcAgent) << "Qt hooks installed.";
}

static bool hooksInstalled()
{
    return qtHookData[QHooks::Startup] == reinterpret_cast<quintptr>(&startupHook);
}

static void installHooks()
{
    if (hooksInstalled()) {
        return;
    }
    internalHooksInstall();
}
Q_COREAPP_STARTUP_FUNCTION(installHooks)

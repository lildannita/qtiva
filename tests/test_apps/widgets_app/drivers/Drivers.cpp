#include "drivers/Drivers.hpp"

#include "EventLog.hpp"
#include "MainWindow.hpp"

#include <QApplication>
#include <QStyleHints>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>

namespace {
constexpr int kRecordingTimeoutMs = 30000;

struct Entry {
    const char *name;
    drivers::Driver driver;
};

const Entry kDrivers[] = {
    { "buttons", &drivers::driveButtons },
};

// The wait keeps the next click from becoming a double click
void clickAt(QWidget *widget, const QPoint &pos)
{
    QWidget *top = widget->window();
    QTest::mouseClick(top->windowHandle(), Qt::LeftButton, Qt::NoModifier, widget->mapTo(top, pos));
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
}
} // namespace

namespace drivers {
Driver find(const QString &name)
{
    for (const auto &entry : kDrivers) {
        if (name == QLatin1String(entry.name)) {
            return entry.driver;
        }
    }
    return nullptr;
}

void run(MainWindow &window, Driver driver)
{
    // The agent sets the property once its recorder is active
    const bool recording
        = QTest::qWaitForWindowExposed(&window)
          && QTest::qWaitFor([] { return qApp->property("qtiva.recording").toBool(); },
                             kRecordingTimeoutMs);
    if (!recording) {
        qCritical("widgets_app: qtiva recording did not start");
        QCoreApplication::exit(1);
        return;
    }
    if (!driver(window)) {
        QCoreApplication::exit(1);
        return;
    }
    window.close();
}

void openArea(MainWindow &window, const QString &title)
{
    auto *areas = window.findChild<QTabWidget *>(QStringLiteral("areas"));
    Q_ASSERT_X(areas, "openArea", "the main window has no area tabs");
    for (int i = 0; i < areas->count(); ++i) {
        if (areas->tabText(i) == title) {
            QTabBar *bar = areas->tabBar();
            clickAt(bar, bar->tabRect(i).center());
            return;
        }
    }
    qFatal("widgets_app: no area '%s'", qPrintable(title));
}

bool clickAndExpect(MainWindow &window, const char *objectName, const QString &expectedEvent)
{
    auto *widget = window.findChild<QWidget *>(QLatin1String(objectName));
    if (!widget) {
        qFatal("widgets_app: no widget '%s'", objectName);
    }
    clickAt(widget, widget->rect().center());

    const auto actual = window.eventLog()->lastEvent();
    if (actual != expectedEvent) {
        qCritical("widgets_app: after clicking '%s' expected '%s', got '%s'", objectName,
                  qPrintable(expectedEvent), qPrintable(actual));
        return false;
    }
    return true;
}
} // namespace drivers

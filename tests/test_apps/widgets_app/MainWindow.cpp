#include "MainWindow.hpp"

#include "EventLog.hpp"
#include "areas/ButtonsArea.hpp"
#include "areas/TextArea.hpp"

#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

MainWindow::MainWindow()
    : areas_(new QTabWidget)
    , eventLog_(new EventLog)
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("widgets_app"));
    areas_->setObjectName(QStringLiteral("areas"));

    addArea(new ButtonsArea(eventLog_), tr("Buttons"));
    addArea(new TextArea(eventLog_), tr("Text"));

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    auto *layout = new QVBoxLayout(central);
    layout->addWidget(areas_, 1);
    layout->addWidget(eventLog_);
    setCentralWidget(central);

    resize(900, 700);
}

// Areas scroll so that they fit a phone screen.
void MainWindow::addArea(QWidget *area, const QString &title)
{
    auto *scroll = new QScrollArea(areas_);
    scroll->setObjectName(area->objectName() + QStringLiteral("Scroll"));
    scroll->setWidgetResizable(true);
    scroll->setWidget(area);
    areas_->addTab(scroll, title);
}

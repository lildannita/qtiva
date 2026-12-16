#include "MainWindow.hpp"

#include "EventLog.hpp"
#include "areas/ButtonsArea.hpp"
#include "areas/ItemViewsArea.hpp"
#include "areas/MenusArea.hpp"
#include "areas/MouseArea.hpp"
#include "areas/PathsArea.hpp"
#include "areas/TextArea.hpp"
#include "areas/UndoArea.hpp"
#include "areas/ValuesArea.hpp"
#include "areas/WindowsArea.hpp"

#include <QMenuBar>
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
    // macOS style turns tab scroll buttons off: nine tabs would fix the minimum window width
    areas_->setUsesScrollButtons(true);
    menuBar()->setObjectName(QStringLiteral("menuBar"));

    addArea(new ButtonsArea(eventLog_), tr("Buttons"));
    addArea(new TextArea(eventLog_), tr("Text"));
    addArea(new ValuesArea(eventLog_), tr("Values"));
    addArea(new ItemViewsArea(eventLog_), tr("Item views"));
    addArea(new MenusArea(eventLog_, menuBar()), tr("Menus"));
    addArea(new UndoArea(eventLog_), tr("Undo"));
    addArea(new WindowsArea(eventLog_), tr("Windows"));
    addArea(new MouseArea(eventLog_), tr("Mouse"));
    addArea(new PathsArea(eventLog_), tr("Paths"));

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

#include "areas/MenusArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QShortcut>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
QAction *makeAction(QWidget *owner, const char *name, const QString &text, EventLog *log)
{
    auto *action = new QAction(text, owner);
    action->setObjectName(QLatin1String(name));
    owner->addAction(action);
    QObject::connect(action, &QAction::triggered, log, [action, log](bool checked) {
        if (action->isCheckable()) {
            log->add(action, checked ? QStringLiteral("on") : QStringLiteral("off"));
        }
        else {
            log->add(action, QStringLiteral("triggered"));
        }
    });
    return action;
}

QMenu *makeMenu(const char *name, const QString &title, QWidget *parent)
{
    auto *menu = new QMenu(title, parent);
    menu->setObjectName(QLatin1String(name));
    return menu;
}

void addShortcut(QWidget *parent, const char *name, const QKeySequence &sequence, EventLog *log)
{
    auto *shortcut = new QShortcut(sequence, parent);
    shortcut->setObjectName(QLatin1String(name));
    QObject::connect(shortcut, &QShortcut::activated, log,
                     [shortcut, log] { log->add(shortcut, QStringLiteral("activated")); });
}
} // namespace

MenusArea::MenusArea(EventLog *log, QMenuBar *menuBar, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("menusArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Menu bar ---
    // On macOS the menu bar is native: Qt sees no clicks in it, only the triggered actions
    {
        auto *file = makeMenu("menusFileMenu", tr("&File"), menuBar);
        auto *save = makeAction(file, "menusSave", tr("&Save"), log);
        save->setShortcut(QKeySequence::Save);

        auto *recent = makeMenu("menusRecentMenu", tr("Open &recent"), file);
        makeAction(recent, "menusRecentFirst", tr("first.txt"), log);
        makeAction(recent, "menusRecentSecond", tr("second.txt"), log);
        file->addMenu(recent);

        file->addSeparator();
        auto *wrap = makeAction(file, "menusWordWrap", tr("&Word wrap"), log);
        wrap->setCheckable(true);

        auto *disabled = makeAction(file, "menusDisabled", tr("Disabled"), log);
        disabled->setEnabled(false);

        menuBar->addMenu(file);
    }

    // --- Tool bar and tool button menu ---
    {
        auto *group = areas::makeGroup("menusToolGroup", tr("Tool bar and tool button menu"), this);
        auto *row = new QHBoxLayout(group);

        auto *toolBar = areas::makeNamed<QToolBar>("menusToolBar", group);
        makeAction(toolBar, "menusCut", tr("Cut"), log);
        makeAction(toolBar, "menusCopy", tr("Copy"), log);
        makeAction(toolBar, "menusPaste", tr("Paste"), log);
        row->addWidget(toolBar);

        auto *popupButton = areas::makeNamed<QToolButton>("menusPopupButton", group);
        popupButton->setText(tr("Popup"));
        popupButton->setPopupMode(QToolButton::InstantPopup);
        auto *popup = makeMenu("menusPopupMenu", QString(), popupButton);
        makeAction(popup, "menusPopupFirst", tr("First"), log);
        makeAction(popup, "menusPopupSecond", tr("Second"), log);
        popupButton->setMenu(popup);
        row->addWidget(popupButton);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Context menu ---
    {
        auto *group = areas::makeGroup("menusContextGroup", tr("Context menu"), this);
        auto *groupLayout = new QVBoxLayout(group);

        auto *target = areas::makeNamed<QLabel>("menusContextTarget", group);
        target->setText(tr("Right-click here"));
        target->setFrameShape(QFrame::StyledPanel);
        target->setMinimumHeight(60);
        target->setContextMenuPolicy(Qt::CustomContextMenu);
        auto *contextMenu = makeMenu("menusContextMenu", QString(), target);
        makeAction(contextMenu, "menusContextRename", tr("Rename"), log);
        makeAction(contextMenu, "menusContextDelete", tr("Delete"), log);
        QObject::connect(target, &QLabel::customContextMenuRequested, contextMenu,
                         [target, contextMenu](const QPoint &pos) {
                             contextMenu->popup(target->mapToGlobal(pos));
                         });
        groupLayout->addWidget(target);

        layout->addWidget(group);
    }

    // --- Standalone shortcuts ---
    // Active while this tab is shown: a QShortcut of a hidden widget does not fire
    {
        auto *group = areas::makeGroup("menusShortcutsGroup", tr("Shortcuts"), this);
        auto *groupLayout = new QVBoxLayout(group);
        groupLayout->addWidget(
            new QLabel(tr("F5, Ctrl+K Ctrl+C, and Ctrl+S from the File menu"), group));
        addShortcut(group, "menusRefresh", QKeySequence(Qt::Key_F5), log);
        addShortcut(group, "menusChord", QKeySequence(QStringLiteral("Ctrl+K, Ctrl+C")), log);
        layout->addWidget(group);
    }

    layout->addStretch();
}

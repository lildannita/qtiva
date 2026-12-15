#include "areas/ButtonsArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QAction>
#include <QCheckBox>
#include <QCommandLinkButton>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {
template <typename Button>
Button *makeButton(const char *name, const QString &text, QWidget *parent)
{
    auto *button = areas::makeNamed<Button>(name, parent);
    button->setText(text);
    return button;
}

void logClicks(QAbstractButton *button, EventLog *log)
{
    QObject::connect(button, &QAbstractButton::clicked, log, [button, log, count = 0]() mutable {
        log->add(button, QStringLiteral("clicked (%1)").arg(++count));
    });
}

void logToggles(QAbstractButton *button, EventLog *log)
{
    QObject::connect(button, &QAbstractButton::toggled, log, [button, log](bool checked) {
        log->add(button, checked ? QStringLiteral("on") : QStringLiteral("off"));
    });
}

QString checkStateName(Qt::CheckState state)
{
    switch (state) {
    case Qt::Unchecked:
        return QStringLiteral("unchecked");
    case Qt::PartiallyChecked:
        return QStringLiteral("partially checked");
    case Qt::Checked:
        return QStringLiteral("checked");
    }
    Q_UNREACHABLE();
}

void logCheckState(QCheckBox *box, EventLog *log)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    QObject::connect(box, &QCheckBox::checkStateChanged, log,
                     [box, log](Qt::CheckState state) { log->add(box, checkStateName(state)); });
#else
    QObject::connect(box, &QCheckBox::stateChanged, log, [box, log](int state) {
        log->add(box, checkStateName(static_cast<Qt::CheckState>(state)));
    });
#endif
}
} // namespace

ButtonsArea::ButtonsArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("buttonsArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Push buttons ---
    {
        auto *group = areas::makeGroup("buttonsPushGroup", tr("Push buttons"), this);
        auto *row = new QHBoxLayout(group);

        auto *push = makeButton<QPushButton>("buttonsPush", tr("Push"), group);
        logClicks(push, log);
        row->addWidget(push);

        auto *pressRelease
            = makeButton<QPushButton>("buttonsPressRelease", tr("Press and release"), group);
        connect(pressRelease, &QPushButton::pressed, log,
                [pressRelease, log] { log->add(pressRelease, QStringLiteral("pressed")); });
        connect(pressRelease, &QPushButton::released, log,
                [pressRelease, log] { log->add(pressRelease, QStringLiteral("released")); });
        row->addWidget(pressRelease);

        auto *toggle = makeButton<QPushButton>("buttonsToggle", tr("Toggle"), group);
        toggle->setCheckable(true);
        logToggles(toggle, log);
        row->addWidget(toggle);

        // Mnemonics are off on macOS, Alt+M clicks it elsewhere
        auto *mnemonic = makeButton<QPushButton>("buttonsMnemonic", tr("&Mnemonic"), group);
        logClicks(mnemonic, log);
        row->addWidget(mnemonic);

        auto *withMenu = makeButton<QPushButton>("buttonsWithMenu", tr("With menu"), group);
        auto *menu = new QMenu(withMenu);
        menu->setObjectName(QStringLiteral("buttonsMenu"));
        for (const auto &[name, text] : { std::pair{ "buttonsMenuFirst", tr("First") },
                                          std::pair{ "buttonsMenuSecond", tr("Second") } }) {
            auto *action = menu->addAction(text);
            action->setObjectName(QLatin1String(name));
            connect(action, &QAction::triggered, log,
                    [action, log] { log->add(action, QStringLiteral("triggered")); });
        }
        withMenu->setMenu(menu);
        row->addWidget(withMenu);

        // Must never reach the log: playback has to refuse a disabled button
        auto *disabled = makeButton<QPushButton>("buttonsDisabled", tr("Disabled"), group);
        disabled->setEnabled(false);
        logClicks(disabled, log);
        row->addWidget(disabled);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Tool and command link buttons ---
    {
        auto *group
            = areas::makeGroup("buttonsToolGroup", tr("Tool and command link buttons"), this);
        auto *row = new QHBoxLayout(group);

        auto *tool = makeButton<QToolButton>("buttonsTool", tr("Tool"), group);
        logClicks(tool, log);
        row->addWidget(tool);

        auto *toolToggle = makeButton<QToolButton>("buttonsToolToggle", tr("Tool toggle"), group);
        toolToggle->setCheckable(true);
        logToggles(toolToggle, log);
        row->addWidget(toolToggle);

        auto *commandLink
            = makeButton<QCommandLinkButton>("buttonsCommandLink", tr("Command link"), group);
        commandLink->setDescription(tr("A button with a description"));
        logClicks(commandLink, log);
        row->addWidget(commandLink);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Check boxes ---
    {
        auto *group = areas::makeGroup("buttonsCheckGroup", tr("Check boxes"), this);
        auto *row = new QHBoxLayout(group);

        auto *check = makeButton<QCheckBox>("buttonsCheck", tr("Check box"), group);
        logCheckState(check, log);
        row->addWidget(check);

        auto *tristate = makeButton<QCheckBox>("buttonsTristate", tr("Tristate check box"), group);
        tristate->setTristate(true);
        logCheckState(tristate, log);
        row->addWidget(tristate);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Radio buttons ---
    {
        auto *group = areas::makeGroup("buttonsRadioGroup", tr("Radio buttons"), this);
        auto *row = new QHBoxLayout(group);

        for (const auto &[name, text] : { std::pair{ "buttonsRadioA", tr("Option A") },
                                          std::pair{ "buttonsRadioB", tr("Option B") },
                                          std::pair{ "buttonsRadioC", tr("Option C") } }) {
            auto *radio = makeButton<QRadioButton>(name, text, group);
            connect(radio, &QRadioButton::toggled, log, [radio, log](bool checked) {
                if (checked) {
                    log->add(radio, QStringLiteral("selected"));
                }
            });
            row->addWidget(radio);
        }

        row->addStretch();
        layout->addWidget(group);
    }

    layout->addStretch();
}

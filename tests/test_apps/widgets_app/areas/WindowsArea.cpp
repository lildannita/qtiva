#include "areas/WindowsArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdlib>

namespace {
constexpr int kCreationDelayMs = 2000;
constexpr int kCrashDelayMs = 1000;
constexpr int kHangDelayMs = 1000;

class SecondWindow : public QWidget {
public:
    SecondWindow(EventLog *log, QWidget *parent)
        : QWidget(parent, Qt::Window)
        , log_(log)
    {
        setObjectName(QStringLiteral("windowsSecondWindow"));
        setWindowTitle(tr("Second window"));
        setAttribute(Qt::WA_DeleteOnClose);

        auto *button = areas::makeButton("secondWindowButton", tr("Click me"), this);
        QObject::connect(button, &QPushButton::clicked, log,
                         [button, log] { log->add(button, QStringLiteral("clicked")); });
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(button);
        resize(300, 120);
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        log_->add(this, QStringLiteral("closed"));
        QWidget::closeEvent(event);
    }

private:
    EventLog *log_;
};

// exec(): a nested event loop, as most applications open their dialogs
void execDialog(QWidget *parent, EventLog *log)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("windowsDialog"));
    dialog.setWindowTitle(QObject::tr("Dialog"));

    auto *name = areas::makeNamed<QLineEdit>("windowsDialogName", &dialog);
    auto *buttons = areas::makeNamed<QDialogButtonBox>("windowsDialogButtons", &dialog);
    buttons->setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto *layout = new QFormLayout(&dialog);
    layout->addRow(QObject::tr("Name"), name);
    layout->addRow(buttons);

    if (dialog.exec() == QDialog::Accepted) {
        log->add(&dialog, QStringLiteral("accepted name = ") + name->text());
    }
    else {
        log->add(&dialog, QStringLiteral("rejected"));
    }
}

void execMessageBox(QWidget *parent, EventLog *log)
{
    QMessageBox box(QMessageBox::Question, QObject::tr("Question"), QObject::tr("Continue?"),
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setObjectName(QStringLiteral("windowsMessageBox"));
    const auto answer
        = box.exec() == QMessageBox::Yes ? QStringLiteral("Yes") : QStringLiteral("No");
    log->add(&box, QStringLiteral("answer ") + answer);
}
} // namespace

WindowsArea::WindowsArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("windowsArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Dialogs and windows ---
    {
        auto *group = areas::makeGroup("windowsOpenGroup", tr("Dialogs and windows"), this);
        auto *row = new QHBoxLayout(group);

        auto *openDialog = areas::makeButton("windowsOpenDialog", tr("Dialog"), group);
        QObject::connect(openDialog, &QPushButton::clicked, this,
                         [this, log] { execDialog(this, log); });
        row->addWidget(openDialog);

        auto *openMessage = areas::makeButton("windowsOpenMessageBox", tr("Message box"), group);
        QObject::connect(openMessage, &QPushButton::clicked, this,
                         [this, log] { execMessageBox(this, log); });
        row->addWidget(openMessage);

        auto *openWindow = areas::makeButton("windowsOpenWindow", tr("Second window"), group);
        QObject::connect(openWindow, &QPushButton::clicked, this,
                         [this, log, window = QPointer<SecondWindow>()]() mutable {
                             if (!window) {
                                 window = new SecondWindow(log, this);
                             }
                             window->show();
                             window->raise();
                         });
        row->addWidget(openWindow);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Created later ---
    // The button appears kCreationDelayMs after the click: playback has to wait for it
    {
        auto *group = areas::makeGroup("windowsDelayGroup", tr("Created later"), this);
        auto *row = new QHBoxLayout(group);

        auto *start = areas::makeButton("windowsStartDelay", tr("Create a button in 2 s"), group);
        QObject::connect(start, &QPushButton::clicked, group, [group, row, log] {
            QTimer::singleShot(kCreationDelayMs, group, [group, row, log] {
                if (group->findChild<QPushButton *>(QStringLiteral("windowsDelayedButton"))) {
                    return;
                }
                auto *delayed = areas::makeButton("windowsDelayedButton", tr("Delayed"), group);
                QObject::connect(delayed, &QPushButton::clicked, log,
                                 [delayed, log] { log->add(delayed, QStringLiteral("clicked")); });
                row->insertWidget(1, delayed);
                log->add(delayed, QStringLiteral("created"));
            });
        });
        row->addWidget(start);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Crash and hang ---
    // The delay lets the click finish: the app dies or hangs between two commands
    {
        auto *group = areas::makeGroup("windowsCrashGroup", tr("Crash"), this);
        auto *row = new QHBoxLayout(group);

        auto *crash = areas::makeButton("windowsStartCrash", tr("Crash in 1 s"), group);
        QObject::connect(crash, &QPushButton::clicked, group, [group] {
            // Not abort(): macOS shows a crash dialog for it
            QTimer::singleShot(kCrashDelayMs, group, [] { std::_Exit(EXIT_FAILURE); });
        });
        row->addWidget(crash);

        auto *hang = areas::makeButton("windowsStartHang", tr("Hang in 1 s"), group);
        QObject::connect(hang, &QPushButton::clicked, group, [group] {
            QTimer::singleShot(kHangDelayMs, group, [] {
                while (true) {
                    QThread::sleep(1);
                }
            });
        });
        row->addWidget(hang);

        row->addStretch();
        layout->addWidget(group);
    }

    layout->addStretch();
}

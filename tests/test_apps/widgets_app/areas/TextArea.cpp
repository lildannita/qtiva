#include "areas/TextArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QComboBox>
#include <QDateEdit>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTextEdit>
#include <QTimeEdit>
#include <QVBoxLayout>

namespace {
// The log shows what the field holds when the user is done with it, not every keystroke
template <typename Field, typename Text> void logFinished(Field *field, EventLog *log, Text text)
{
    QObject::connect(field, &Field::editingFinished, log,
                     [field, log, text] { log->add(field, QStringLiteral("finished ") + text()); });
}

void logFinishedText(QLineEdit *edit, EventLog *log)
{
    logFinished(edit, log, [edit] { return edit->text(); });
}

void logFinishedText(QAbstractSpinBox *box, EventLog *log)
{
    logFinished(box, log, [box] { return box->text(); });
}

// Enter, Tab and Esc reach a line edit as key presses but change no text
class KeyLogger : public QObject {
public:
    KeyLogger(EventLog *log, QObject *parent)
        : QObject(parent)
        , log_(log)
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::KeyPress) {
            return false;
        }
        const int key = static_cast<QKeyEvent *>(event)->key();
        switch (key) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            log_->add(watched, QStringLiteral("key ")
                                   + QKeySequence(key).toString(QKeySequence::PortableText));
            break;
        }
        return false;
    }

private:
    EventLog *log_;
};
} // namespace

TextArea::TextArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("textArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Line edits ---
    {
        auto *group = areas::makeGroup("textLineGroup", tr("Line edits"), this);
        auto *form = new QFormLayout(group);

        auto *plain = areas::makeNamed<QLineEdit>("textLine", group);
        logFinishedText(plain, log);
        form->addRow(tr("Plain"), plain);

        auto *password = areas::makeNamed<QLineEdit>("textPassword", group);
        password->setEchoMode(QLineEdit::Password);
        logFinishedText(password, log);
        form->addRow(tr("Password"), password);

        auto *mask = areas::makeNamed<QLineEdit>("textMask", group);
        mask->setInputMask(QStringLiteral("000-000;_"));
        logFinishedText(mask, log);
        form->addRow(tr("Mask 000-000"), mask);

        // editingFinished is not emitted while the text is not acceptable
        auto *validated = areas::makeNamed<QLineEdit>("textValidated", group);
        validated->setValidator(new QIntValidator(0, 999, validated));
        logFinishedText(validated, log);
        form->addRow(tr("Integer 0-999"), validated);

        auto *keys = areas::makeNamed<QLineEdit>("textKeys", group);
        keys->installEventFilter(new KeyLogger(log, keys));
        form->addRow(tr("Enter, Tab, Esc"), keys);

        layout->addWidget(group);
    }

    // --- Multi-line editors ---
    // They have no editingFinished: scripts verify their text directly
    {
        auto *group = areas::makeGroup("textMultiGroup", tr("Multi-line editors"), this);
        auto *form = new QFormLayout(group);

        auto *rich = areas::makeNamed<QTextEdit>("textRich", group);
        rich->setMaximumHeight(80);
        form->addRow(QStringLiteral("QTextEdit"), rich);

        auto *plain = areas::makeNamed<QPlainTextEdit>("textPlain", group);
        plain->setMaximumHeight(80);
        form->addRow(QStringLiteral("QPlainTextEdit"), plain);

        layout->addWidget(group);
    }

    // --- Numbers, dates and times ---
    // C locale and fixed formats: scripts must not depend on the system decimal separator
    // and date format
    {
        auto *group = areas::makeGroup("textNumbersGroup", tr("Numbers, dates and times"), this);
        group->setLocale(QLocale::c());
        auto *form = new QFormLayout(group);

        auto *spin = areas::makeNamed<QSpinBox>("textSpin", group);
        spin->setRange(0, 1000);
        spin->setSuffix(QStringLiteral(" pcs"));
        logFinishedText(spin, log);
        form->addRow(tr("Integer"), spin);

        auto *doubleSpin = areas::makeNamed<QDoubleSpinBox>("textDoubleSpin", group);
        doubleSpin->setRange(0, 100);
        doubleSpin->setDecimals(2);
        logFinishedText(doubleSpin, log);
        form->addRow(tr("Decimal"), doubleSpin);

        auto *date = areas::makeNamed<QDateEdit>("textDate", group);
        date->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        date->setDate(QDate(2026, 1, 15));
        logFinishedText(date, log);
        form->addRow(tr("Date"), date);

        auto *time = areas::makeNamed<QTimeEdit>("textTime", group);
        time->setDisplayFormat(QStringLiteral("HH:mm:ss"));
        time->setTime(QTime(12, 30, 0));
        logFinishedText(time, log);
        form->addRow(tr("Time"), time);

        auto *dateTime = areas::makeNamed<QDateTimeEdit>("textDateTime", group);
        dateTime->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm"));
        dateTime->setDateTime(QDateTime(QDate(2026, 1, 15), QTime(12, 30)));
        logFinishedText(dateTime, log);
        form->addRow(tr("Date and time"), dateTime);

        layout->addWidget(group);
    }

    // --- Key sequence and editable combo box ---
    {
        auto *group = areas::makeGroup("textOtherGroup", tr("Key sequence and combo box"), this);
        auto *form = new QFormLayout(group);

        auto *sequence = areas::makeNamed<QKeySequenceEdit>("textKeySequence", group);
        logFinished(sequence, log, [sequence] {
            return sequence->keySequence().toString(QKeySequence::PortableText);
        });
        form->addRow(tr("Key sequence"), sequence);

        // The typed text goes to the combo's inner line edit, the log names the combo
        auto *combo = areas::makeNamed<QComboBox>("textCombo", group);
        combo->setEditable(true);
        combo->addItems({ tr("Apple"), tr("Banana"), tr("Cherry") });
        QObject::connect(combo->lineEdit(), &QLineEdit::editingFinished, log, [combo, log] {
            log->add(combo, QStringLiteral("finished ") + combo->currentText());
        });
        form->addRow(tr("Editable combo box"), combo);

        layout->addWidget(group);
    }

    layout->addStretch();
}

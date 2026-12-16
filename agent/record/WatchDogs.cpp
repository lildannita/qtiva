#include "WatchDogs.hpp"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QMetaMethod>
#include <QQuickItem>
#include <QWidget>

namespace {
constexpr int kSafetyTimeoutMs = 15000;
QMetaMethod signalMethod(const QObject *obj, const char *signature) noexcept
{
    const auto *mo = obj->metaObject();
    const int idx = mo->indexOfSignal(signature);
    return idx >= 0 ? mo->method(idx) : QMetaMethod{};
}
} // namespace

namespace qtiva::agent::record {
KeyWatchDog::KeyWatchDog(QObject *parent) noexcept
    : QObject(parent)
{
    safetyTimer_.setSingleShot(true);
    safetyTimer_.setInterval(kSafetyTimeoutMs);
    connect(&safetyTimer_, &QTimer::timeout, this, [this] {
        if (isArmed()) {
            emit flushRequested();
        }
    });
}

void KeyWatchDog::disconnectEditingFinished() noexcept
{
    if (editingFinishedConn_) {
        QObject::disconnect(editingFinishedConn_);
        editingFinishedConn_ = {};
    }
}

void KeyWatchDog::disarm() noexcept
{
    disconnectEditingFinished();
    safetyTimer_.stop();
    armedEditor_ = nullptr;
    widgetClass_ = WidgetClass::None;
    quickClass_ = QuickClass::None;
    kind_ = Kind::None;
    armedText_.clear();
}

void KeyWatchDog::armForWidget(const QWidget *editor, WidgetClass cls, const QString &text) noexcept
{
    if (editor == nullptr || editor == armedEditor_) {
        return;
    }
    disarm();

    armedEditor_ = editor;
    widgetClass_ = cls;
    armedText_ = text;

    auto signalFlush = [this] { emit flushRequested(); };

    if (auto *line = qobject_cast<const QLineEdit *>(editor)) {
        editingFinishedConn_
            = QObject::connect(line, &QLineEdit::editingFinished, this, signalFlush);
        kind_ = Kind::HasEditingFinished;
    }
    else if (auto *spin = qobject_cast<const QAbstractSpinBox *>(editor)) {
        editingFinishedConn_
            = QObject::connect(spin, &QAbstractSpinBox::editingFinished, this, signalFlush);
        kind_ = Kind::HasEditingFinished;
    }
    else if (auto *kse = qobject_cast<const QKeySequenceEdit *>(editor)) {
        editingFinishedConn_
            = QObject::connect(kse, &QKeySequenceEdit::editingFinished, this, signalFlush);
        kind_ = Kind::HasEditingFinished;
    }
    else if (auto *combo = qobject_cast<const QComboBox *>(editor)) {
        if (combo->isEditable() && combo->lineEdit() != nullptr) {
            editingFinishedConn_ = QObject::connect(combo->lineEdit(), &QLineEdit::editingFinished,
                                                    this, signalFlush);
            kind_ = Kind::HasEditingFinished;
        }
        else {
            kind_ = Kind::FocusOnly;
        }
    }
    else {
        // QTextEdit, QPlainTextEdit - no editingFinished, flushed by focus/timer.
        kind_ = Kind::FocusOnly;
    }

    safetyTimer_.start();
}

void KeyWatchDog::armForQuickItem(const QQuickItem *editor, QuickClass cls,
                                  const QString &text) noexcept
{
    if (editor == nullptr || editor == armedEditor_) {
        return;
    }
    disarm();

    armedEditor_ = editor;
    quickClass_ = cls;
    armedText_ = text;

    // QQuickTextInput::editingFinished is declared in QtQuick private
    // headers that we don't want to include. We look it up by signature
    // through the metaObject and connect via QMetaMethod.
    const auto senderSignal = signalMethod(editor, "editingFinished()");
    if (senderSignal.isValid()) {
        const auto receiverSignal = signalMethod(this, "flushRequested()");
        Q_ASSERT(receiverSignal.isValid());
        editingFinishedConn_ = QObject::connect(editor, senderSignal, this, receiverSignal);
        kind_ = Kind::HasEditingFinished;
    }
    else {
        kind_ = Kind::FocusOnly;
    }

    safetyTimer_.start();
}
} // namespace qtiva::agent::record

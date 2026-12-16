#include "EventLog.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVBoxLayout>

EventLog::EventLog(QWidget *parent)
    : QWidget(parent)
    , lastEvent_(new QLabel(this))
    , history_(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("eventLogPanel"));
    lastEvent_->setObjectName(QStringLiteral("lastEvent"));
    // A long event must not widen the window
    lastEvent_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    history_->setObjectName(QStringLiteral("eventLog"));
    history_->setReadOnly(true);
    history_->setMaximumHeight(120);

    auto *lastRow = new QHBoxLayout;
    lastRow->addWidget(new QLabel(tr("Last event:"), this));
    lastRow->addWidget(lastEvent_, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(lastRow);
    layout->addWidget(history_);
}

void EventLog::add(const QObject *source, const QString &event)
{
    add(source->objectName(), event);
}

void EventLog::add(const QString &source, const QString &event)
{
    const auto line = QStringLiteral("%1: %2").arg(source, event);
    lastEvent_->setText(line);
    history_->appendPlainText(line);
}

QString EventLog::lastEvent() const
{
    return lastEvent_->text();
}

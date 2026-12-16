#include "areas/MouseArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
QPoint eventPos(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

QString buttonName(Qt::MouseButton button)
{
    switch (button) {
    case Qt::LeftButton:
        return QStringLiteral("left");
    case Qt::RightButton:
        return QStringLiteral("right");
    case Qt::MiddleButton:
        return QStringLiteral("middle");
    default:
        return QStringLiteral("other");
    }
}

QString pointName(const QPoint &point)
{
    return QStringLiteral("(%1, %2)").arg(point.x()).arg(point.y());
}

class Canvas : public QFrame {
public:
    Canvas(EventLog *log, QWidget *parent)
        : QFrame(parent)
        , log_(log)
    {
        setObjectName(QStringLiteral("mouseCanvas"));
        setFrameShape(QFrame::StyledPanel);
        setFixedSize(300, 200);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        log_->add(this, QStringLiteral("pressed %1 at %2")
                            .arg(buttonName(event->button()), pointName(eventPos(event))));
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        log_->add(this, QStringLiteral("double clicked %1 at %2")
                            .arg(buttonName(event->button()), pointName(eventPos(event))));
    }

    void wheelEvent(QWheelEvent *event) override
    {
        log_->add(this, QStringLiteral("wheel %1").arg(event->angleDelta().y()));
        event->accept();
    }

private:
    EventLog *log_;
};
} // namespace

MouseArea::MouseArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("mouseArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Canvas ---
    {
        auto *group = areas::makeGroup("mouseCanvasGroup", tr("Canvas"), this);
        auto *groupLayout = new QVBoxLayout(group);
        groupLayout->addWidget(new Canvas(log, group));
        layout->addWidget(group);
    }

    // --- Scroll area ---
    {
        auto *group = areas::makeGroup("mouseScrollGroup", tr("Scroll area"), this);
        auto *groupLayout = new QVBoxLayout(group);

        auto *scroll = areas::makeNamed<QScrollArea>("mouseScroll", group);
        auto *content = new QWidget(scroll);
        content->setObjectName(QStringLiteral("mouseScrollContent"));
        auto *contentLayout = new QVBoxLayout(content);
        for (int i = 1; i <= 50; ++i) {
            contentLayout->addWidget(new QLabel(QStringLiteral("Line %1").arg(i), content));
        }
        scroll->setWidget(content);
        scroll->setFixedHeight(150);
        QObject::connect(scroll->verticalScrollBar(), &QScrollBar::valueChanged, log,
                         [scroll, log](int value) {
                             log->add(scroll, QStringLiteral("scrolled to %1").arg(value));
                         });
        groupLayout->addWidget(scroll);

        layout->addWidget(group);
    }

    layout->addStretch();
}

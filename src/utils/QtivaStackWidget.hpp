#pragma once

#include <QStackedWidget>

namespace qtiva::utils {
class QtivaStackWidget : public QStackedWidget {
    Q_OBJECT
public:
    explicit QtivaStackWidget(QWidget *parent = nullptr)
        : QStackedWidget(parent)
    {
    }
    QSize sizeHint() const override
    {
        if (const QWidget *w = currentWidget()) {
            return w->sizeHint();
        }
        return QStackedWidget::sizeHint();
    }
    QSize minimumSizeHint() const override
    {
        if (const QWidget *w = currentWidget()) {
            return w->minimumSizeHint();
        }
        return QStackedWidget::minimumSizeHint();
    }
};
} // namespace qtiva::utils

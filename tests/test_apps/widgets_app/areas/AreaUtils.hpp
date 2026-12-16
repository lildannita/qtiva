#pragma once

#include <QGroupBox>
#include <QPushButton>
#include <QString>

namespace areas {
template <typename Widget> Widget *makeNamed(const char *name, QWidget *parent)
{
    auto *widget = new Widget(parent);
    widget->setObjectName(QLatin1String(name));
    return widget;
}

template <typename Button = QPushButton>
Button *makeButton(const char *name, const QString &text, QWidget *parent)
{
    auto *button = makeNamed<Button>(name, parent);
    button->setText(text);
    return button;
}

inline QGroupBox *makeGroup(const char *name, const QString &title, QWidget *parent)
{
    auto *group = makeNamed<QGroupBox>(name, parent);
    group->setTitle(title);
    return group;
}
} // namespace areas

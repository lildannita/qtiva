#pragma once

#include <QGroupBox>
#include <QString>

namespace areas {
template <typename Widget> Widget *makeNamed(const char *name, QWidget *parent)
{
    auto *widget = new Widget(parent);
    widget->setObjectName(QLatin1String(name));
    return widget;
}

inline QGroupBox *makeGroup(const char *name, const QString &title, QWidget *parent)
{
    auto *group = makeNamed<QGroupBox>(name, parent);
    group->setTitle(title);
    return group;
}
} // namespace areas

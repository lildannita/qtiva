#include "areas/PathsArea.hpp"

#include "EventLog.hpp"

#include <QCheckBox>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <memory>

namespace {
QPushButton *makeLoggedButton(const QString &text, QWidget *parent, EventLog *log)
{
    auto *button = new QPushButton(text, parent);
    QObject::connect(button, &QPushButton::clicked, log,
                     [button, log] { log->add(button->text(), QStringLiteral("clicked")); });
    return button;
}
} // namespace

PathsArea::PathsArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pathsArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Siblings of one class ---
    {
        auto *group = new QGroupBox(tr("Siblings of one class"), this);
        auto *row = new QHBoxLayout(group);
        for (int i = 1; i <= 3; ++i) {
            row->addWidget(makeLoggedButton(QStringLiteral("Same %1").arg(i), group, log));
        }

        auto *firstField = new QLineEdit(group);
        firstField->setPlaceholderText(QStringLiteral("First field"));
        auto *secondField = new QLineEdit(group);
        secondField->setPlaceholderText(QStringLiteral("Second field"));
        for (auto *field : { firstField, secondField }) {
            QObject::connect(field, &QLineEdit::editingFinished, log, [field, log] {
                log->add(field->placeholderText(), QStringLiteral("finished ") + field->text());
            });
            row->addWidget(field);
        }

        auto *check = new QCheckBox(QStringLiteral("Unnamed check"), group);
        QObject::connect(check, &QCheckBox::toggled, log, [check, log](bool checked) {
            log->add(check->text(), checked ? QStringLiteral("on") : QStringLiteral("off"));
        });
        row->addWidget(check);

        row->addStretch();
        layout->addWidget(group);
    }

    // --- Nesting ---
    {
        auto *group = new QGroupBox(tr("Nesting"), this);
        auto *outer = new QWidget(group);
        auto *inner = new QWidget(outer);
        auto *frame = new QFrame(inner);
        frame->setFrameShape(QFrame::StyledPanel);

        (new QHBoxLayout(frame))->addWidget(makeLoggedButton(QStringLiteral("Nested"), frame, log));
        (new QHBoxLayout(inner))->addWidget(frame);
        (new QHBoxLayout(outer))->addWidget(inner);
        auto *groupLayout = new QHBoxLayout(group);
        groupLayout->addWidget(outer);
        groupLayout->addStretch();
        layout->addWidget(group);
    }

    // --- Siblings added and removed ---
    // Paths hold indexes at the moment of the action: once "Item 1" is removed, "Item 2" takes
    // its index
    {
        auto *group = new QGroupBox(tr("Siblings added and removed"), this);
        auto *groupLayout = new QVBoxLayout(group);

        auto *items = new QWidget(group);
        auto *itemsRow = new QHBoxLayout(items);
        itemsRow->setContentsMargins(0, 0, 0, 0);
        // Numbers keep growing after removals, so every item has its own text
        const auto addItem = [items, itemsRow, log, count = std::make_shared<int>(0)] {
            auto *item = makeLoggedButton(QStringLiteral("Item %1").arg(++*count), items, log);
            itemsRow->addWidget(item);
            return item;
        };

        auto *controls = new QHBoxLayout;
        auto *add = new QPushButton(QStringLiteral("Add item"), group);
        auto *remove = new QPushButton(QStringLiteral("Remove first item"), group);
        controls->addWidget(add);
        controls->addWidget(remove);
        controls->addStretch();

        for (int i = 0; i < 3; ++i) {
            addItem();
        }
        QObject::connect(add, &QPushButton::clicked, log, [add, addItem, log] {
            log->add(add->text(), QStringLiteral("added ") + addItem()->text());
        });
        QObject::connect(remove, &QPushButton::clicked, log, [remove, itemsRow, log] {
            auto *first = itemsRow->count() > 0 ? itemsRow->itemAt(0)->widget() : nullptr;
            if (!first) {
                log->add(remove->text(), QStringLiteral("nothing to remove"));
                return;
            }
            const auto text = static_cast<QPushButton *>(first)->text();
            delete first;
            log->add(remove->text(), QStringLiteral("removed ") + text);
        });

        groupLayout->addLayout(controls);
        groupLayout->addWidget(items);
        layout->addWidget(group);
    }

    layout->addStretch();
}

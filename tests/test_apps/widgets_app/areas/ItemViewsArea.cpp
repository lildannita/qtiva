#include "areas/ItemViewsArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QColumnView>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QFormLayout>
#include <QListView>
#include <QListWidget>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTableWidget>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int kViewHeight = 180;
const QStringList kFruits
    = { QStringLiteral("Apple"), QStringLiteral("Banana"), QStringLiteral("Cherry") };

class ComboDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *combo = new QComboBox(parent);
        combo->addItems(kFruits);
        return combo;
    }

    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        static_cast<QComboBox *>(editor)->setCurrentText(index.data(Qt::EditRole).toString());
    }

    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        model->setData(index, static_cast<QComboBox *>(editor)->currentText(), Qt::EditRole);
    }
};

// The default date editor takes the system locale, not the one of its parents
class DateDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *edit = new QDateEdit(parent);
        edit->setLocale(QLocale::c());
        edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        return edit;
    }
};

QString cellName(const QModelIndex &index)
{
    return QStringLiteral("[%1, %2]").arg(index.row()).arg(index.column());
}

// Call after the view is filled, so that filling it is not logged
void logView(QAbstractItemView *view, EventLog *log)
{
    QObject::connect(view->selectionModel(), &QItemSelectionModel::currentChanged, log,
                     [view, log](const QModelIndex &current) {
                         if (current.isValid()) {
                             log->add(view, QStringLiteral("current ") + current.data().toString());
                         }
                     });
    QObject::connect(
        view, &QAbstractItemView::doubleClicked, log, [view, log](const QModelIndex &index) {
            log->add(view, QStringLiteral("double clicked ") + index.data().toString());
        });
    QObject::connect(
        view->model(), &QAbstractItemModel::dataChanged, log,
        [view, log](const QModelIndex &topLeft) {
            log->add(
                view,
                QStringLiteral("edited %1 = %2").arg(cellName(topLeft), topLeft.data().toString()));
        });
}

void logExpansion(QTreeView *tree, EventLog *log)
{
    QObject::connect(tree, &QTreeView::expanded, log, [tree, log](const QModelIndex &index) {
        log->add(tree, QStringLiteral("expanded ") + index.data().toString());
    });
    QObject::connect(tree, &QTreeView::collapsed, log, [tree, log](const QModelIndex &index) {
        log->add(tree, QStringLiteral("collapsed ") + index.data().toString());
    });
}

// Fruits (Apple, Banana), Vegetables (Carrot, Potato (Early, Late)), Berries
QStandardItemModel *makeTreeModel(QObject *parent)
{
    auto *model = new QStandardItemModel(parent);
    auto *fruits = new QStandardItem(QStringLiteral("Fruits"));
    fruits->appendRow(new QStandardItem(QStringLiteral("Apple")));
    fruits->appendRow(new QStandardItem(QStringLiteral("Banana")));
    auto *vegetables = new QStandardItem(QStringLiteral("Vegetables"));
    vegetables->appendRow(new QStandardItem(QStringLiteral("Carrot")));
    auto *potato = new QStandardItem(QStringLiteral("Potato"));
    potato->appendRow(new QStandardItem(QStringLiteral("Early")));
    potato->appendRow(new QStandardItem(QStringLiteral("Late")));
    vegetables->appendRow(potato);
    model->appendRow(fruits);
    model->appendRow(vegetables);
    model->appendRow(new QStandardItem(QStringLiteral("Berries")));
    return model;
}
} // namespace

ItemViewsArea::ItemViewsArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("itemViewsArea"));
    auto *layout = new QVBoxLayout(this);

    // --- Item widgets ---
    // The list is longer than the view: selecting a far item needs a scroll
    {
        auto *group = areas::makeGroup("viewsWidgetsGroup", tr("Item widgets"), this);
        auto *form = new QFormLayout(group);

        auto *list = areas::makeNamed<QListWidget>("viewsListWidget", group);
        for (int i = 1; i <= 30; ++i) {
            auto *item = new QListWidgetItem(QStringLiteral("Item %1").arg(i), list);
            item->setFlags(item->flags() | Qt::ItemIsEditable);
        }
        list->setFixedHeight(kViewHeight);
        logView(list, log);
        form->addRow(QStringLiteral("QListWidget"), list);

        auto *table = areas::makeNamed<QTableWidget>("viewsTableWidget", group);
        table->setRowCount(10);
        table->setColumnCount(4);
        for (int row = 0; row < table->rowCount(); ++row) {
            for (int column = 0; column < table->columnCount(); ++column) {
                table->setItem(row, column,
                               new QTableWidgetItem(QStringLiteral("%1-%2").arg(row).arg(column)));
            }
        }
        table->setFixedHeight(kViewHeight);
        logView(table, log);
        form->addRow(QStringLiteral("QTableWidget"), table);

        auto *tree = areas::makeNamed<QTreeWidget>("viewsTreeWidget", group);
        tree->setHeaderLabels({ tr("Name"), tr("Kind") });
        for (const auto &top : { QStringLiteral("North"), QStringLiteral("South") }) {
            auto *topItem = new QTreeWidgetItem(tree, { top, tr("region") });
            for (int i = 1; i <= 3; ++i) {
                new QTreeWidgetItem(topItem,
                                    { QStringLiteral("%1 %2").arg(top).arg(i), tr("city") });
            }
        }
        tree->setFixedHeight(kViewHeight);
        logView(tree, log);
        logExpansion(tree, log);
        form->addRow(QStringLiteral("QTreeWidget"), tree);

        layout->addWidget(group);
    }

    // --- Model views and cell editors ---
    // Columns: text (line edit), number (spin box), date (date edit), fruit (combo box delegate).
    // C locale: dates in editors and cells must not depend on the system.
    {
        auto *group = areas::makeGroup("viewsModelGroup", tr("Model views and cell editors"), this);
        group->setLocale(QLocale::c());
        auto *form = new QFormLayout(group);

        auto *tableModel = new QStandardItemModel(8, 4, group);
        tableModel->setHorizontalHeaderLabels({ tr("Name"), tr("Count"), tr("Date"), tr("Fruit") });
        for (int row = 0; row < tableModel->rowCount(); ++row) {
            tableModel->setData(tableModel->index(row, 0), QStringLiteral("Row %1").arg(row));
            tableModel->setData(tableModel->index(row, 1), row * 10);
            tableModel->setData(tableModel->index(row, 2), QDate(2026, 1, 1 + row));
            tableModel->setData(tableModel->index(row, 3), kFruits.at(row % kFruits.size()));
        }
        auto *table = areas::makeNamed<QTableView>("viewsTableView", group);
        table->setModel(tableModel);
        table->setItemDelegateForColumn(2, new DateDelegate(table));
        table->setItemDelegateForColumn(3, new ComboDelegate(table));
        table->setFixedHeight(kViewHeight);
        logView(table, log);
        form->addRow(QStringLiteral("QTableView"), table);

        auto *listModel = new QStandardItemModel(group);
        for (const auto &fruit : kFruits) {
            listModel->appendRow(new QStandardItem(fruit));
        }
        auto *list = areas::makeNamed<QListView>("viewsListView", group);
        list->setModel(listModel);
        list->setFixedHeight(kViewHeight / 2);
        logView(list, log);
        form->addRow(QStringLiteral("QListView"), list);

        auto *tree = areas::makeNamed<QTreeView>("viewsTreeView", group);
        tree->setModel(makeTreeModel(tree));
        tree->setFixedHeight(kViewHeight);
        logView(tree, log);
        logExpansion(tree, log);
        form->addRow(QStringLiteral("QTreeView"), tree);

        auto *columns = areas::makeNamed<QColumnView>("viewsColumnView", group);
        columns->setModel(makeTreeModel(columns));
        columns->setFixedHeight(kViewHeight);
        logView(columns, log);
        form->addRow(QStringLiteral("QColumnView"), columns);

        layout->addWidget(group);
    }

    // --- Selection ---
    {
        auto *group = areas::makeGroup("viewsSelectionGroup", tr("Selection"), this);
        auto *form = new QFormLayout(group);

        auto *table = areas::makeNamed<QTableWidget>("viewsSelectionTable", group);
        table->setRowCount(5);
        table->setColumnCount(5);
        table->setSelectionMode(QAbstractItemView::ExtendedSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setFixedHeight(kViewHeight);
        QObject::connect(table, &QTableWidget::itemSelectionChanged, log, [table, log] {
            auto indexes = table->selectionModel()->selectedIndexes();
            if (indexes.isEmpty()) {
                log->add(table, QStringLiteral("selected nothing"));
                return;
            }
            std::sort(indexes.begin(), indexes.end());
            QStringList cells;
            for (const auto &index : indexes) {
                cells.append(cellName(index));
            }
            log->add(table, QStringLiteral("selected ") + cells.join(QLatin1Char(' ')));
        });
        form->addRow(tr("Extended selection"), table);

        layout->addWidget(group);
    }

    layout->addStretch();
}

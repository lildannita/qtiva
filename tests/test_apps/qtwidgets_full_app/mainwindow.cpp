#include "mainwindow.h"

#include <QToolButton>
#include <QAction>
#include <QKeySequence>
#include <QShortcut>
#include <QUndoCommand>
#include <QLabel>
#include <QStandardItemModel>
#include <QStringListModel>
#include <QTimer>
#include <QVector>
#include <QEvent>

#include "ui_mainwindow.h"
#include "dialog.h"
#include "customDelegate.h"

class MyCommand : public QUndoCommand {
public:
    MyCommand(uint8_t id, QLabel *label, QUndoCommand *parent = nullptr)
        : QUndoCommand(parent)
        , id_(id)
        , label_(label)
    {
        setText("Command №" + QString::number(id));
    }
    void undo() override
    {
        if (label_->text() == "Reseted") {
            label_->clear();
        }
        label_->setText(label_->text() + QStringLiteral("U(%1)|").arg(id_));
    }
    void redo() override
    {
        if (label_->text() == "Reseted") {
            label_->clear();
        }
        label_->setText(label_->text() + QStringLiteral("R(%1)|").arg(id_));
    }

private:
    QLabel *label_ = nullptr;
    uint8_t id_ = 0;
};

MainWindow::MainWindow(QWidget *parent) noexcept
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , tableViewModel(new QStandardItemModel(5, 3, this))
    , treeViewModel(new QStandardItemModel(this))
    , columnViewModel(new QStandardItemModel(this))
    , customListViewModel(new QStandardItemModel(this))
    , listViewModel(new QStringListModel(this))
    , undoStack(new QUndoStack(this))
{
    ui->setupUi(this);

    ui->menuBar->addAction("Dynamic");

    // Keys that only a shortcut takes: a menu action, standalone shortcuts
    // and a button mnemonic (off on macOS)
    auto *saveAction = ui->menuMenu->addAction("Save");
    saveAction->setShortcut(QKeySequence("Ctrl+S"));
    connect(saveAction, &QAction::triggered, this,
            [this] { ui->label->setText("Save Action Triggered"); });
    auto *refreshShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(refreshShortcut, &QShortcut::activated, this,
            [this] { ui->label->setText("F5 Shortcut Activated"); });
    auto *chordShortcut = new QShortcut(QKeySequence("Ctrl+K, Ctrl+C"), this);
    connect(chordShortcut, &QShortcut::activated, this,
            [this] { ui->label->setText("Ctrl+K, Ctrl+C Shortcut Activated"); });
    ui->simplePushButton->setText("&Simple Button");

    // Инициализация QToolButtons
    for (int i = 0; i < 15; i++) {
        QToolButton *btn = new QToolButton(this);
        if (i == 0) {
            connect(btn, &QToolButton::clicked, this, &MainWindow::openFirstDialog);
            btn->setText("Open Simple Dialog");
            buttonForSimpleDialog = btn;
        }
        else if (i == 1) {
            connect(btn, &QToolButton::clicked, this, &MainWindow::openSecondDialog);
            btn->setText("Open Another Dialog");
            buttonForAnotherDialog = btn;
        }
        else {
            if (i == 2) {
                simpleToolButton = btn;
            }
            btn->setText("ToolButton" + QString::number(i));
        }
        ui->toolBar->addWidget(btn);
    }

    // Инициализация QTableView и QTableWidget
    ui->tableWidget->setColumnCount(3);
    ui->tableWidget->setRowCount(5);
    ui->tableWidget->setHorizontalHeaderLabels(QStringList() << "Столбец 1"
                                                             << "Столбец 2");
    for (int row = 0; row < 5; ++row) {
        for (int column = 0; column < 3; ++column) {
            const auto cellName = QString("Ячейка %1, %2").arg(row).arg(column);
            QStandardItem *item = new QStandardItem(cellName);
            tableViewModel->setItem(row, column, item);

            ui->tableWidget->setItem(row, column, new QTableWidgetItem(cellName));
        }
    }
    ui->tableView->setModel(tableViewModel);

    // Инициализация QTreeView
    QStandardItem *rootItem0 = new QStandardItem("Элемент 0");
    QStandardItem *rootItem1 = new QStandardItem("Элемент 1");
    QStandardItem *childItem0 = new QStandardItem("Подэлемент 0");
    QStandardItem *childItem1 = new QStandardItem("Подэлемент 1");
    QStandardItem *subChildItem0 = new QStandardItem("Подподэлемент 0");
    childItem0->appendRow(subChildItem0);
    rootItem0->appendRow(childItem0);
    rootItem1->appendRow(childItem1);
    treeViewModel->invisibleRootItem()->appendRow(rootItem0);
    treeViewModel->invisibleRootItem()->appendRow(rootItem1);
    ui->treeView->setModel(treeViewModel);

    // Инициализация QTreeWidget
    QTreeWidgetItem *rootWidget0
        = new QTreeWidgetItem(ui->treeWidget, QStringList() << "Элемент 0");
    QTreeWidgetItem *rootWidget1
        = new QTreeWidgetItem(ui->treeWidget, QStringList() << "Элемент 1");
    QTreeWidgetItem *childWidget0
        = new QTreeWidgetItem(rootWidget0, QStringList() << "Подэлемент 0");
    QTreeWidgetItem *childWidget1
        = new QTreeWidgetItem(rootWidget1, QStringList() << "Подэлемент 1");
    QTreeWidgetItem *subChildWidget0
        = new QTreeWidgetItem(childWidget0, QStringList() << "Подподэлемент 0");

    // Инициализация QListView и QListWidget
    QStringList list;
    for (int i = 0; i < 10; i++) {
        list << "Элемент " + QString::number(i);
        ui->listWidget->addItem(list.at(i));
    }
    listViewModel->setStringList(list);
    ui->listView->setModel(listViewModel);

    ui->custom_listView->setModel(customListViewModel);
    ui->custom_listView->setItemDelegate(new CustomItemDelegate(this));
    for (int i = 0; i < 5; ++i) {
        auto *item = new QStandardItem(QString("Название %1").arg(i));
        item->setData(QString("Значение %1").arg(i), Qt::UserRole);
        item->setData(QColor::fromHsv(rand() % 255, 255, 255, 255), Qt::BackgroundRole);
        customListViewModel->appendRow(item);
    }
    connect(ui->custom_listView, &QListView::clicked, this, &MainWindow::openFirstDialog);

    // Инициализация QUndoView
    for (int i = 0; i < 5; i++) {
        auto cmd = new MyCommand(i, ui->undoAndColumnLabel);
        undoStack->push(cmd);
    }
    ui->undoView->setStack(undoStack);

    // Инициализация QColumnView
    QStandardItem *rootItem = columnViewModel->invisibleRootItem();
    QStandardItem *item0 = new QStandardItem("Пункт 0");
    QStandardItem *item1 = new QStandardItem("Пункт 1");
    rootItem->appendRow(item0);
    rootItem->appendRow(item1);
    QStandardItem *subItem0 = new QStandardItem("Подпункт 0");
    item0->appendRow(subItem0);
    QStandardItem *subItem1 = new QStandardItem("Подпункт 1");
    item1->appendRow(subItem1);
    subItem0->appendRow(new QStandardItem("Подподпункт 0"));
    ui->columnView->setModel(columnViewModel);

    // Ввод текста в QTextBrowser и обработка нажатия на ссылку
    ui->textBrowser->setHtml(R"(
        <h1>Пример ссылки</h1>
        <p>Это пример текста с <a href="action:show_message">кликабельной ссылкой</a>.</p>
    )");
    QObject::connect(ui->textBrowser, &QTextBrowser::anchorClicked, [this](const QUrl &url) {
        if (url.scheme() == "action" && url.path() == "show_message") {
            ui->label->setText("Link clicked -> TextBrowser::readOnly = false");
            ui->textBrowser->setReadOnly(false);
        }
    });
}

MainWindow::~MainWindow() noexcept
{
    delete ui;
}

void MainWindow::openFirstDialog() noexcept
{
    Dialog *dialog = new Dialog(false, this);
    dialog->exec();
}

void MainWindow::openSecondDialog() noexcept
{
    Dialog *dialog = new Dialog(true, this);
    dialog->exec();
}

void MainWindow::on_checkablePushButton_clicked(bool checked)
{
    ui->label->setText(
        QStringLiteral("Checkable Button Toggled: %1").arg(checked ? "true" : "false"));
}

void MainWindow::on_simplePushButton_clicked()
{
    ui->label->setText("Simple Button Clicked");
}

void MainWindow::on_closeButton_clicked()
{
    QCoreApplication::exit(0);
}

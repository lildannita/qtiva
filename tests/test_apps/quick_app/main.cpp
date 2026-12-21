#include <QGuiApplication>
#include <QList>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QUrl>

#include "feed_model.hpp"
#include "paged_model.hpp"
#include "reports.hpp"

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QtQml/qqml.h>

#include "qquicktreeview_p.h"
#endif

namespace {
QList<QStandardItem *> makeTreeRow(const QString &name, int size, bool isFolder)
{
    return { new QStandardItem(name), new QStandardItem(QStringLiteral("%1 KB").arg(size)),
             new QStandardItem(isFolder ? QStringLiteral("Folder") : QStringLiteral("File")) };
}

// Three levels and three columns, more top-level rows than fit on screen. Every name is
// unique, so a script can find a node by its text. Every third top-level node and every odd
// second-level node is a leaf.
QStandardItemModel *createTreeModel(QObject *parent)
{
    auto *model = new QStandardItemModel(0, 3, parent);
    model->setHorizontalHeaderLabels(
        { QStringLiteral("Name"), QStringLiteral("Size"), QStringLiteral("Type") });
    for (int i = 0; i < 30; ++i) {
        const auto hasChildren = i % 3 != 2;
        auto row = makeTreeRow(QStringLiteral("Node %1").arg(i), i + 1, hasChildren);
        if (hasChildren) {
            for (int j = 0; j < 5; ++j) {
                const auto hasGrandchildren = j % 2 == 0;
                auto child = makeTreeRow(QStringLiteral("Node %1.%2").arg(i).arg(j), j + 1,
                                         hasGrandchildren);
                if (hasGrandchildren) {
                    for (int k = 0; k < 3; ++k) {
                        child.first()->appendRow(makeTreeRow(
                            QStringLiteral("Node %1.%2.%3").arg(i).arg(j).arg(k), k + 1, false));
                    }
                }
                row.first()->appendRow(child);
            }
        }
        model->appendRow(row);
    }
    return model;
}

// More cells than fit on screen along both axes
QStandardItemModel *createTableModel(QObject *parent)
{
    constexpr int kRows = 100;
    constexpr int kColumns = 20;
    auto *model = new QStandardItemModel(kRows, kColumns, parent);
    for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            model->setItem(row, column,
                           new QStandardItem(QStringLiteral("r%1c%2").arg(row).arg(column)));
        }
    }
    return model;
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void registerTreeView()
{
    constexpr auto uri = "QtQuick.TreeView";
    qmlRegisterModule(uri, 2, 15);
    qmlRegisterTypesAndRevisions<QQuickTableViewForeign, QQuickTreeViewStyleHints, QQuickTreeView>(
        uri, 2);
    qmlRegisterType(QUrl(QStringLiteral("qrc:/qttreeview/TreeView.qml")), uri, 2, 15, "TreeView");
}
#endif
} // namespace

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QGuiApplication app(argc, argv);

    // One style on every platform: native styles differ in control sizes, and some of them
    // do not allow customizing controls. Basic has its own palette: it does not turn dark with
    // the system, unlike Fusion.
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QQuickStyle::setStyle(QStringLiteral("Basic"));
#else
    QQuickStyle::setStyle(QStringLiteral("Default"));
#endif
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    registerTreeView();
#endif

    qmlRegisterType<ReportRow>("QuickApp", 1, 0, "ReportRow");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("treeModel"), createTreeModel(&app));
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), createTableModel(&app));
    engine.rootContext()->setContextProperty(QStringLiteral("reportsModel"),
                                             new ReportsModel(&app));
    engine.rootContext()->setContextProperty(QStringLiteral("pagedModel"), new PagedModel(&app));
    engine.rootContext()->setContextProperty(QStringLiteral("feedModel"), new FeedModel(&app));

    const QUrl url(QStringLiteral("qrc:/main.qml"));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl) {
                QCoreApplication::exit(-1);
            }
        },
        Qt::QueuedConnection);
    engine.load(url);

    return app.exec();
}

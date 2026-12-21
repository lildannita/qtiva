#pragma once

#include <QAbstractListModel>
#include <QQuickItem>
#include <QString>

// A C++ delegate with an enum property and a dynamic one, and a C++ model that gives the same
// value as a plain int role, as models often do. findDelegate() by the enum key has to look
// past the role.
class ReportRow : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString reportName MEMBER reportName_ NOTIFY reportNameChanged)
    Q_PROPERTY(State reportState MEMBER reportState_ NOTIFY reportStateChanged)

public:
    enum State {
        Draft,
        Review,
        Published,
    };
    Q_ENUM(State)

    using QQuickItem::QQuickItem;

    // A dynamic property, as apps set them from C++. The bindings of the delegate are set by now.
    void componentComplete() override
    {
        QQuickItem::componentComplete();
        setProperty("reportKey", reportName_.toUpper());
    }

signals:
    void reportNameChanged();
    void reportStateChanged();

private:
    QString reportName_;
    State reportState_ = Draft;
};

class ReportsModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        StateRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : kRows;
    }

    // Only "Report 27" is published: far down, the view has not created its delegate
    QVariant data(const QModelIndex &index, int role) const override
    {
        const auto number = index.row() + 1;
        switch (role) {
        case NameRole:
            return QStringLiteral("Report %1").arg(number);
        case StateRole:
            return static_cast<int>(number == 27      ? ReportRow::Published
                                    : number % 2 == 0 ? ReportRow::Review
                                                      : ReportRow::Draft);
        default:
            return {};
        }
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return { { NameRole, "reportName" }, { StateRole, "reportState" } };
    }

private:
    static constexpr int kRows = 30;
};

#pragma once

#include <QAbstractListModel>
#include <QString>

// Gives its rows page by page, as SQL models do: the view asks for the next page when it
// creates the last delegate.
class PagedModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : loaded_;
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        return role == NameRole ? QStringLiteral("Record %1").arg(index.row() + 1) : QVariant();
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return { { NameRole, "recordName" } };
    }

    bool canFetchMore(const QModelIndex &parent) const override
    {
        return !parent.isValid() && loaded_ < kRows;
    }

    void fetchMore(const QModelIndex &parent) override
    {
        if (!canFetchMore(parent)) {
            return;
        }
        beginInsertRows({}, loaded_, loaded_ + kPageRows - 1);
        loaded_ += kPageRows;
        endInsertRows();
    }

private:
    static constexpr int kPageRows = 20;
    static constexpr int kRows = 4 * kPageRows;

    int loaded_ = kPageRows;
};

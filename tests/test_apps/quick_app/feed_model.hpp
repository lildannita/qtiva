#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QTimer>

// Adds a row every millisecond while `growing` is set, much faster than the window is drawn:
// the view nearly always has rows it has not laid out yet.
class FeedModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool growing READ growing WRITE setGrowing NOTIFY growingChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
    };

    explicit FeedModel(QObject *parent = nullptr)
        : QAbstractListModel(parent)
    {
        timer_.setTimerType(Qt::PreciseTimer);
        timer_.setInterval(1);
        connect(&timer_, &QTimer::timeout, this, [this] {
            beginInsertRows({}, rows_, rows_);
            ++rows_;
            endInsertRows();
        });
    }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_;
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        return role == NameRole ? QStringLiteral("Message %1").arg(index.row() + 1) : QVariant();
    }

    QHash<int, QByteArray> roleNames() const override
    {
        return { { NameRole, "messageName" } };
    }

    bool growing() const
    {
        return timer_.isActive();
    }

    void setGrowing(bool growing)
    {
        if (growing == timer_.isActive()) {
            return;
        }
        if (growing) {
            timer_.start();
        }
        else {
            timer_.stop();
        }
        emit growingChanged();
    }

signals:
    void growingChanged();

private:
    QTimer timer_;
    int rows_ = 50;
};

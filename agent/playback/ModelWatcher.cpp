#include "ModelWatcher.hpp"

#include <QAbstractItemModel>
#include <QThread>
#include <QVariant>

#include <algorithm>

namespace qtiva::agent::playback {
void ModelWatcher::watch(QObject *view) noexcept
{
    Q_ASSERT(view != nullptr);
    Q_ASSERT_X(thread() == QThread::currentThread() && view->thread() == thread(),
               "ModelWatcher::watch", "the watcher or the view is not on the GUI thread");
    if (views_.find(view) != views_.end()) {
        return;
    }
    // The signals of private Qt Quick classes: connected by name. countChanged
    // covers the rows of models without signals of their own (a JS array).
    const auto modelChanged = connect(view, SIGNAL(modelChanged()), this, SLOT(onModelChanged()));
    const auto countChanged = connect(view, SIGNAL(countChanged()), this, SLOT(onCountChanged()));
    Q_ASSERT_X(modelChanged && countChanged, "ModelWatcher::watch",
               "a QML view without modelChanged() or countChanged()");
    connect(view, &QObject::destroyed, this, &ModelWatcher::onViewDestroyed);
    watchModel(view, views_[view]);
}

handlers::ViewGenerations ModelWatcher::generations(const QObject *view) const noexcept
{
    const auto it = views_.find(view);
    Q_ASSERT_X(it != views_.end(), "ModelWatcher::generations", "a view nobody watches");
    return it != views_.end() ? it->second.generations : handlers::ViewGenerations{};
}

void ModelWatcher::onModelChanged() noexcept
{
    auto *view = sender();
    const auto it = views_.find(view);
    if (it == views_.end()) {
        return;
    }
    auto &watched = it->second;
    ++watched.generations.model;
    ++watched.generations.rows;
    releaseModel(view, watched);
    watchModel(view, watched);
}

void ModelWatcher::onRowsChanged() noexcept
{
    // Several views may share the model
    const auto *model = sender();
    for (auto &entry : views_) {
        if (entry.second.model == model) {
            ++entry.second.generations.rows;
        }
    }
}

void ModelWatcher::onCountChanged() noexcept
{
    const auto it = views_.find(sender());
    if (it != views_.end()) {
        ++it->second.generations.count;
    }
}

void ModelWatcher::onViewDestroyed(QObject *view) noexcept
{
    const auto it = views_.find(view);
    if (it == views_.end()) {
        return;
    }
    releaseModel(view, it->second);
    views_.erase(it);
}

void ModelWatcher::watchModel(QObject *view, Watched &watched) noexcept
{
    auto *object = view->property("model").value<QObject *>();
    if (object == nullptr) {
        return;
    }
    // Moves and layout changes keep the count. A model several views share
    // is connected once.
    auto *model = qobject_cast<QAbstractItemModel *>(object);
    if (model == nullptr) {
        // An ObjectModel or DelegateModel tells all its changes with a signal
        // of a private type: connected by name
        if (object->metaObject()->indexOfSignal("modelUpdated(QQmlChangeSet,bool)") >= 0) {
            watched.model = object;
            connect(object, SIGNAL(modelUpdated(QQmlChangeSet, bool)), this, SLOT(onRowsChanged()),
                    Qt::UniqueConnection);
        }
        return;
    }
    watched.model = model;
    connect(model, &QAbstractItemModel::rowsInserted, this, &ModelWatcher::onRowsChanged,
            Qt::UniqueConnection);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &ModelWatcher::onRowsChanged,
            Qt::UniqueConnection);
    connect(model, &QAbstractItemModel::rowsMoved, this, &ModelWatcher::onRowsChanged,
            Qt::UniqueConnection);
    connect(model, &QAbstractItemModel::layoutChanged, this, &ModelWatcher::onRowsChanged,
            Qt::UniqueConnection);
    connect(model, &QAbstractItemModel::modelReset, this, &ModelWatcher::onRowsChanged,
            Qt::UniqueConnection);
}

void ModelWatcher::releaseModel(const QObject *view, Watched &watched) noexcept
{
    if (watched.model == nullptr) {
        return;
    }
    const auto shared = std::any_of(views_.cbegin(), views_.cend(), [&](const auto &entry) {
        return entry.first != view && entry.second.model == watched.model;
    });
    if (!shared) {
        disconnect(watched.model, nullptr, this, nullptr);
    }
    watched.model = nullptr;
}
} // namespace qtiva::agent::playback

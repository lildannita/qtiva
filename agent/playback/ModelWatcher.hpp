#pragma once

#include <QObject>
#include <QPointer>

#include <unordered_map>

#include "handlers/view_cell.hpp"

namespace qtiva::agent::playback {
/// Counts the changes of the models of QML views and of their rows.
/// GUI thread only.
class ModelWatcher final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    /// Starts counting the changes of `view`, once per view
    void watch(QObject *view) noexcept;
    /// The changes of a view watch() was called for
    handlers::ViewGenerations generations(const QObject *view) const noexcept;

private slots:
    void onModelChanged() noexcept;
    void onRowsChanged() noexcept;
    void onCountChanged() noexcept;
    void onViewDestroyed(QObject *view) noexcept;

private:
    struct Watched {
        handlers::ViewGenerations generations;
        // An item model, ObjectModel or DelegateModel
        QPointer<QObject> model;
    };
    std::unordered_map<const QObject *, Watched> views_;

    void watchModel(QObject *view, Watched &watched) noexcept;
    void releaseModel(const QObject *view, Watched &watched) noexcept;
};
} // namespace qtiva::agent::playback

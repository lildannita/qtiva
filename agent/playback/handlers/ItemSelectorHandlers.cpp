#include "ItemSelectorHandlers.hpp"

#include <QComboBox>
#include <QLatin1String>
#include <QMetaObject>
#include <QObject>
#include <QStringLiteral>
#include <QTabBar>
#include <QVariant>

#include "class_check.hpp"
#include "property_writer.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

constexpr ClassList kSelectItemClasses = { "QComboBox", "QQuickComboBox", "QQuickTumbler" };
constexpr ClassList kSelectTabItemClasses = { "QTabBar" };
constexpr ClassList kSelectViewItemClasses = { "QQuickPathView", "QQuickSwipeView" };

bool readCount(QObject *target, int &out, ActionOutcome &inner) noexcept
{
    const auto raw = target->property("count");
    if (!raw.isValid()) {
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        inner.diagnostic = QStringLiteral("target does not expose a 'count' property");
        return false;
    }
    const auto count = raw.toInt();
    if (count <= 0) {
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        inner.diagnostic = QStringLiteral("target has no selectable items");
        return false;
    }
    out = count;
    return true;
}

bool readTextAt(QObject *target, int idx, QString &out, ActionOutcome &inner) noexcept
{
    if (auto *combo = qobject_cast<QComboBox *>(target)) {
        out = combo->itemText(idx);
        return true;
    }
    if (auto *tabBar = qobject_cast<QTabBar *>(target)) {
        out = tabBar->tabText(idx);
        return true;
    }
    if (target->inherits("QQuickComboBox")) {
        QString result;
        const bool ok = QMetaObject::invokeMethod(target, "textAt", Qt::DirectConnection,
                                                  Q_RETURN_ARG(QString, result), Q_ARG(int, idx));
        if (!ok) {
            inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
            inner.diagnostic = QStringLiteral("invokeMethod 'textAt' failed");
            return false;
        }
        out = result;
        return true;
    }
    // QQuickTumbler reaches here
    inner.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
    inner.objectClass = QString::fromUtf8(target->metaObject()->className());
    inner.diagnostic = QStringLiteral("class does not support text retrieval per item");
    return false;
}

int findByText(QObject *target, const QString &text, int count, ActionOutcome &inner) noexcept
{
    if (auto *combo = qobject_cast<QComboBox *>(target)) {
        return combo->findText(text);
    }
    if (auto *tabBar = qobject_cast<QTabBar *>(target)) {
        for (int i = 0; i < count; ++i) {
            if (tabBar->tabText(i) == text) {
                return i;
            }
        }
        return -1;
    }
    if (target->inherits("QQuickComboBox")) {
        int found = -1;
        const bool ok = QMetaObject::invokeMethod(target, "find", Qt::DirectConnection,
                                                  Q_RETURN_ARG(int, found), Q_ARG(QString, text));
        if (!ok) {
            inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
            inner.diagnostic = QStringLiteral("invokeMethod 'find' failed");
            return -1;
        }
        return found;
    }
    inner.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
    inner.objectClass = QString::fromUtf8(target->metaObject()->className());
    inner.diagnostic = QStringLiteral("class does not support text lookup");
    return -1;
}

void applyIndex(QObject *target, int idx, ActionOutcome &inner) noexcept
{
    if (auto *combo = qobject_cast<QComboBox *>(target)) {
        combo->setCurrentIndex(idx);
    }
    else if (auto *tabBar = qobject_cast<QTabBar *>(target)) {
        tabBar->setCurrentIndex(idx);
    }
    else if (target->inherits("QQuickComboBox") || target->inherits("QQuickTumbler")
             || target->inherits("QQuickPathView") || target->inherits("QQuickSwipeView")) {
        handlers::writeQuickProperty(target, "currentIndex", QVariant(idx), inner);
    }
    else {
        Q_UNREACHABLE();
    }
}

bool hasIndexParam(const QJsonObject &params) noexcept
{
    const auto v = params.value(QLatin1String(qtiva::ipc::playback::key::kIndex));
    return v.isDouble();
}
bool hasTextParam(const QJsonObject &params) noexcept
{
    const auto v = params.value(QLatin1String(qtiva::ipc::playback::key::kTextMatch));
    return v.isString();
}

ActionOutcome performIndexedSelection(const handlers::ActionContext &ctx, bool allowText) noexcept
{
    const auto hasIndex = hasIndexParam(ctx.params);
    const auto hasText = allowText && hasTextParam(ctx.params);
    if (!hasIndex && (!allowText || !hasText)) {
        ActionOutcome res;
        res.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        res.diagnostic = allowText ? QStringLiteral("neither 'index' nor 'text_match' was provided")
                                   : QStringLiteral("'index' was not provided");
        return res;
    }

    const auto requestedIdx
        = hasIndex ? ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kIndex)).toInt(-1)
                   : -1;
    const auto requestedText
        = hasText
              ? ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kTextMatch)).toString()
              : QString();

    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(),
        [liveTarget, hasIndex, hasText, requestedIdx, requestedText](ActionOutcome &inner) {
            auto *const target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }
            int count = 0;
            if (!readCount(target, count, inner)) {
                return;
            }

            int finalIdx = -1;
            if (hasIndex) {
                if (requestedIdx < 0 || requestedIdx >= count) {
                    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                    inner.diagnostic = QStringLiteral("index %1 is out of range [0, %2)")
                                           .arg(requestedIdx)
                                           .arg(count);
                    return;
                }
                finalIdx = requestedIdx;

                if (hasText) {
                    QString actualText;
                    if (!readTextAt(target, finalIdx, actualText, inner)) {
                        return;
                    }
                    if (actualText != requestedText) {
                        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                        inner.diagnostic = QStringLiteral("text at index %1 is '%2', expected '%3'")
                                               .arg(finalIdx)
                                               .arg(actualText, requestedText);
                        return;
                    }
                }
            }
            else if (hasText) {
                const auto foundIdx = findByText(target, requestedText, count, inner);
                if (!inner.ok()) {
                    return;
                }
                if (foundIdx < 0) {
                    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                    inner.diagnostic
                        = QStringLiteral("item with text '%1' was not found").arg(requestedText);
                    return;
                }
                finalIdx = foundIdx;
            }
            else {
                Q_UNREACHABLE();
            }

            applyIndex(target, finalIdx, inner);
        });
}
} // namespace

namespace qtiva::agent::playback::handlers {

// ---------------------------------------------------------------------------
// SelectItemHandler
// ---------------------------------------------------------------------------

bool SelectItemHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kSelectItemClasses, *outcome);
}

ActionOutcome SelectItemHandler::perform(const ActionContext &ctx) noexcept
{
    return performIndexedSelection(ctx, true);
}

// ---------------------------------------------------------------------------
// SelectTabItemHandler
// ---------------------------------------------------------------------------

bool SelectTabItemHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kSelectTabItemClasses, *outcome);
}

ActionOutcome SelectTabItemHandler::perform(const ActionContext &ctx) noexcept
{
    return performIndexedSelection(ctx, true);
}

// ---------------------------------------------------------------------------
// SelectViewItemHandler
// ---------------------------------------------------------------------------

bool SelectViewItemHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kSelectViewItemClasses, *outcome);
}

ActionOutcome SelectViewItemHandler::perform(const ActionContext &ctx) noexcept
{
    return performIndexedSelection(ctx, false);
}
} // namespace qtiva::agent::playback::handlers

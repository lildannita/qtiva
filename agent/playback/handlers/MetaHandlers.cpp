#include "MetaHandlers.hpp"

#include <QJsonValue>
#include <QLatin1String>
#include <QMetaObject>
#include <QMetaProperty>
#include <QObject>
#include <QStringLiteral>
#include <QVariant>

#include "common/ipc_playback_protocol.hpp"
#include "playback/GuiBridge.hpp"
#include "utils/property_serializer.hpp"

namespace {
bool resolveMetaProperty(const QObject *target, const QString &propertyName,
                         QMetaProperty &outProperty,
                         qtiva::agent::playback::ActionOutcome *outcome) noexcept
{
    if (propertyName.isEmpty()) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InvalidRequest;
            outcome->diagnostic = QStringLiteral("property name is empty");
        }
        return false;
    }
    const auto *metaObject = target->metaObject();
    const auto idx = metaObject->indexOfProperty(propertyName.toUtf8().constData());
    if (idx < 0) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::PropertyNotFound;
            outcome->missingProperty = propertyName;
        }
        return false;
    }
    outProperty = metaObject->property(idx);
    // TODO: do we need to treat not readable property as error?
    // if (!outProperty.isReadable()) {
    //     if (outcome != nullptr) {
    //         outcome->errorCode = pb::Error::PropertyNotFound;
    //         outcome->missingProperty = propertyName;
    //         outcome->diagnostic = QStringLiteral("property exists but is not readable");
    //     }
    //     return false;
    // }
    return true;
}
} // namespace

namespace qtiva::agent::playback::handlers {

// ---------------------------------------------------------------------------
// GetPropertyHandler
// ---------------------------------------------------------------------------

ActionOutcome GetPropertyHandler::perform(const ActionContext &ctx) noexcept
{
    const auto propertyName
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kProperty)).toString();
    if (propertyName.isEmpty()) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("property name is empty");
        return outcome;
    }
    const auto liveTarget = *ctx.target;

    ActionOutcome outcome;
    ctx.guiBridge->runInGuiThreadSync([liveTarget, &propertyName, &outcome]() {
        auto *const target = liveTarget.get();
        if (target == nullptr) {
            outcome.setTargetGone();
            return;
        }
        const auto *metaObject = target->metaObject();
        const auto idx = metaObject->indexOfProperty(propertyName.toUtf8().constData());
        if (idx < 0) {
            outcome.result = QJsonValue(QJsonValue::Null);
            return;
        }
        const auto mp = metaObject->property(idx);
        // TODO: do we need to treat not readable property as error?
        // if (!mp.isReadable()) {
        //     outcome.errorCode = pb::Error::PropertyNotFound;
        //     outcome.missingProperty = propertyName;
        //     outcome.diagnostic = QStringLiteral("property exists but is not readable");
        //     return;
        // }
        outcome.result = utils::serializeProperty(target, mp);
    });
    return outcome;
}

// ---------------------------------------------------------------------------
// GetEnvHandler
// ---------------------------------------------------------------------------

ActionOutcome GetEnvHandler::perform(const ActionContext &ctx) noexcept
{
    const auto variable
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kVariable)).toString();
    if (variable.isEmpty()) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("environment variable name is empty");
        return outcome;
    }

    ActionOutcome outcome;
    const auto name = variable.toUtf8();
    if (!qEnvironmentVariableIsSet(name.constData())) {
        outcome.result = QJsonValue(QJsonValue::Null);
        return outcome;
    }
    const auto bytes = qgetenv(name.constData());
    outcome.result = QString::fromLocal8Bit(bytes);
    return outcome;
}

// ---------------------------------------------------------------------------
// VerifyHandler
// ---------------------------------------------------------------------------

bool VerifyHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    // The dispatcher calls isReady() right after it set the target, on the
    // same GUI step, so a missing object here is a bug, not a destroyed one
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    Q_ASSERT_X(target != nullptr, "VerifyHandler::isReady", "called without a live target");
    if (target == nullptr) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InternalError;
            outcome->diagnostic = QStringLiteral("null target in VerifyHandler");
        }
        return false;
    }

    const auto propertyName
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kProperty)).toString();
    const auto expected
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kExpected)).toString();

    QMetaProperty mp;
    if (!resolveMetaProperty(target, propertyName, mp, outcome)) {
        return false;
    }

    const auto actual = utils::serializeProperty(target, mp);
    if (actual == expected) {
        // Match -> ready
        return true;
    }

    // Mismatch is a SOFT outcome: errorCode stays None so the dispatcher
    // sees Readiness::NotReady (not HardError) and keeps polling.
    if (outcome != nullptr) {
        outcome->actualValue = actual;
        outcome->expectedValue = expected;
        outcome->missingProperty = propertyName;
    }
    return false;
}
} // namespace qtiva::agent::playback::handlers

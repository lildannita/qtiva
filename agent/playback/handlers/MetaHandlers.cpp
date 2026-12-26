#include "MetaHandlers.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QJsonValue>
#include <QLatin1String>
#include <QLocale>
#include <QMetaObject>
#include <QMetaProperty>
#include <QObject>
#include <QStringLiteral>
#include <QVariant>

#include "common/ipc_playback_protocol.hpp"
#include "playback/GuiBridge.hpp"
#include "utils/property_value.hpp"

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
        bool exists = false;
        QString error;
        const auto read = utils::readNamedProperty(target, propertyName, exists, error);
        if (!exists) {
            // No result: undefined in the script
            return;
        }
        if (read.has_value()) {
            const auto value = utils::toScriptValue(*read, utils::EnumForm::Number);
            if (value.ok()) {
                outcome.result = value.value;
                return;
            }
            error = value.error;
        }
        outcome.errorCode = qtiva::ipc::playback::Error::UnsupportedValue;
        outcome.missingProperty = propertyName;
        outcome.diagnostic = error;
    });
    return outcome;
}

// ---------------------------------------------------------------------------
// GetAppEnvHandler
// ---------------------------------------------------------------------------

ActionOutcome GetAppEnvHandler::perform(const ActionContext &ctx) noexcept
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
// AppLocaleHandler
// ---------------------------------------------------------------------------

ActionOutcome AppLocaleHandler::perform(const ActionContext &ctx) noexcept
{
    ActionOutcome outcome;
    // The app may be changing the default locale in its GUI thread right now
    ctx.guiBridge->runInGuiThreadSync([&outcome]() { outcome.result = QLocale().name(); });
    return outcome;
}

// ---------------------------------------------------------------------------
// AppTranslateHandler
// ---------------------------------------------------------------------------

ActionOutcome AppTranslateHandler::perform(const ActionContext &ctx) noexcept
{
    const auto context
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kContext)).toString().toUtf8();
    const auto text
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kText)).toString().toUtf8();
    ActionOutcome outcome;
    if (context.isEmpty() || text.isEmpty()) {
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("translation context or text is empty");
        return outcome;
    }

    // The app may install its own QTranslator, which expects the GUI thread
    ctx.guiBridge->runInGuiThreadSync([&context, &text, &outcome]() {
        outcome.result = QCoreApplication::translate(context.constData(), text.constData());
    });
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
    const auto expected = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kExpected));
    if (expected.isUndefined()) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InvalidRequest;
            outcome->diagnostic = QStringLiteral("expected value is missing");
        }
        return false;
    }

    if (propertyName.isEmpty()) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InvalidRequest;
            outcome->diagnostic = QStringLiteral("property name is empty");
        }
        return false;
    }

    bool exists = false;
    QString error;
    const auto read = utils::readNamedProperty(target, propertyName, exists, error);
    if (!exists) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::PropertyNotFound;
            outcome->missingProperty = propertyName;
        }
        return false;
    }
    if (!read.has_value()) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::UnsupportedValue;
            outcome->missingProperty = propertyName;
            outcome->diagnostic = error;
        }
        return false;
    }
    const auto &actual = *read;
    const auto match = utils::matchValue(actual, expected);
    switch (match.kind) {
    case utils::MatchKind::Match:
        return true;
    case utils::MatchKind::Unsupported:
    case utils::MatchKind::InvalidExpected:
        if (outcome != nullptr) {
            outcome->errorCode = match.kind == utils::MatchKind::Unsupported
                                     ? qtiva::ipc::playback::Error::UnsupportedValue
                                     : qtiva::ipc::playback::Error::InvalidExpectedValue;
            outcome->missingProperty = propertyName;
            outcome->diagnostic = match.diagnostic;
        }
        return false;
    case utils::MatchKind::Mismatch:
        break;
    }

    // Mismatch is a SOFT outcome: errorCode stays None so the dispatcher
    // sees Readiness::NotReady (not HardError) and keeps polling. A value
    // of another type too: a QML var may change its type.
    if (outcome != nullptr) {
        outcome->mismatch = true;
        // A value with no JS form (NaN) stays undefined
        outcome->actualValue = utils::toScriptValue(actual, utils::EnumForm::Number).value;
        outcome->actualType = utils::valueTypeName(actual);
        outcome->expectedValue = expected;
        outcome->missingProperty = propertyName;
    }
    return false;
}
} // namespace qtiva::agent::playback::handlers

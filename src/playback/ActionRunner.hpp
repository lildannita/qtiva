#pragma once

#include <QJSEngine>
#include <QJSValue>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>

#include <functional>
#include <utility>

#include "ScriptRunner.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace qtiva::playback {
// ---------------------------------------------------------------------------
// JS object markers
// ---------------------------------------------------------------------------

inline constexpr char kAppHandleMark[] = "__qtivaAppHandle";
inline constexpr char kTargetRefMark[] = "__qtivaTargetRef";
inline constexpr char kTargetHandleMark[] = "__qtivaTargetHandle";
inline constexpr char kTargetPathMark[] = "__qtivaTargetPath";
inline constexpr char kTargetMappingIdMark[] = "__qtivaTargetMappingId";
inline constexpr char kTargetDelegateQueryMark[] = "__qtivaTargetDelegateQuery";
inline constexpr char kTargetDelegateKeyMark[] = "__qtivaTargetDelegateKey";

// ---------------------------------------------------------------------------
// Argument unwrapping helpers
// ---------------------------------------------------------------------------

bool argPassed(const QJSValue &arg) noexcept;
QString getApiUsageError() noexcept;

std::pair<quint64, JsOptError> unwrapHandleId(const QJSValue &handle,
                                              bool isAppHandle = false) noexcept;
std::pair<int, JsOptError> unwrapTimeout(double timeout) noexcept;
std::pair<int, JsOptError> unwrapJsTimeout(const QJSValue &raw) noexcept;
std::pair<QString, JsOptError> unwrapMappingId(const QJSValue &target) noexcept;
std::pair<int, JsOptError> unwrapMouseButton(const QJSValue &raw) noexcept;
/// "Ctrl+Shift" -> Qt::KeyboardModifiers, names as keyEvent takes them, case-insensitive.
std::pair<int, JsOptError> unwrapModifiers(const QJSValue &raw) noexcept;
std::pair<QString, JsOptError> unwrapString(const QJSValue &raw, bool nonEmpty) noexcept;
std::pair<int, JsOptError> unwrapChangeType(const QJSValue &raw) noexcept;

// ---------------------------------------------------------------------------
// Action pipeline
// ---------------------------------------------------------------------------

/// What the runner must do to turn `target` into a ResolvedTarget.
enum class TargetSource {
    /// `target` is either a chained TargetRef object, or a non-empty mapping id string.
    TargetRefOrMapping,
    /// `target` must be a non-empty mapping id string.
    MappingOnly,
    /// No `target` is required - the JsBridge passes QJSValue() as `target`
    /// and the runner only needs to know the current AUT (handle) so the
    /// IPC request can be routed to it.
    Targetless,
    /// `target` is the app itself, as launch() returned it.
    App,
};

/// Whether the JsBridge method exposes an optional trailing timeout argument.
enum class TimeoutPolicy {
    NotAccepted,
    Accepted,
};

/// What to return to the script.
enum class ResultShape {
    /// Return undefined.
    None,
    /// Return a chainable TargetRef object built from the resolvedTarget.
    TargetRef,
    /// Return an array of TargetRef objects.
    TargetRefs,
    /// Return a custom value built from the reply's `result` field.
    Custom,
};

/// Per-method specification, supplied at the JsBridge call site.
struct CallSpec {
    ipc::playback::Command command;
    TargetSource targetSource = TargetSource::TargetRefOrMapping;
    TimeoutPolicy timeoutPolicy = TimeoutPolicy::NotAccepted;
    ResultShape resultShape = ResultShape::None;
};

/// Reads positional command-specific arguments from `args` and writes them
/// into `out` as JSON fields.
using ParamsBuilder = std::function<JsOptError(const QJSValueList &args, QJsonObject &out)>;
/// Builds the JS-side return value from the `result` field of the IPC reply.
using ResultMapper = std::function<QJSValue(const QJsonValue &replyResult, QJSEngine &engine)>;

class ActionRunner {
public:
    /// Single executor shared by every action-style JsBridge method.
    static QJSValue run(ScriptRunner &runner, const CallSpec &spec, const QJSValue &target,
                        const QJSValueList &extraArgs, const QJSValue &timeoutArg,
                        const ParamsBuilder &buildParams, const ResultMapper &mapResult) noexcept;
};
} // namespace qtiva::playback

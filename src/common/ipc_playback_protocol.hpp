#pragma once

#include <Qt>

namespace qtiva::ipc::playback::key {
inline constexpr char kRequestId[] = "request_id";
inline constexpr char kCommandType[] = "command_type";
inline constexpr char kTimeoutMs[] = "timeout_ms";
inline constexpr char kOk[] = "ok";
inline constexpr char kErrorCode[] = "error_code";
inline constexpr char kElapsedMs[] = "elapsed_ms";
inline constexpr char kProperty[] = "property";
inline constexpr char kResult[] = "result";
inline constexpr char kChecked[] = "checked";
inline constexpr char kCheckState[] = "check_state";
inline constexpr char kText[] = "text";
inline constexpr char kVariable[] = "variable";
inline constexpr char kContext[] = "context";
inline constexpr char kButton[] = "button";
inline constexpr char kModifiers[] = "modifiers";
inline constexpr char kKey[] = "key";
inline constexpr char kX[] = "x";
inline constexpr char kY[] = "y";
inline constexpr char kIndex[] = "index";
inline constexpr char kTextMatch[] = "text_match";
inline constexpr char kValue[] = "value";
inline constexpr char kSecondValue[] = "second_value";
inline constexpr char kChangeType[] = "change_type";
inline constexpr char kDeltaX[] = "delta_x";
inline constexpr char kDeltaY[] = "delta_y";
inline constexpr char kAngleDeltaX[] = "angle_delta_x";
inline constexpr char kAngleDeltaY[] = "angle_delta_y";
inline constexpr char kIndexPath[] = "index_path";
inline constexpr char kColumn[] = "column";
inline constexpr char kCells[] = "cells";
inline constexpr char kRangeParent[] = "parent";
inline constexpr char kRangeRows[] = "rows";
inline constexpr char kRangeColumns[] = "columns";
inline constexpr char kRangeAll[] = "ALL";
inline constexpr char kExpected[] = "expected";
inline constexpr char kHoldMs[] = "hold_ms";
inline constexpr char kDelegateQuery[] = "delegate_query";
inline constexpr char kDelegateKey[] = "delegate_key";
inline constexpr char kDelegateKeys[] = "delegate_keys";

// Error context - optional structured fields the agent sends together
// with a non-zero error_code so the daemon can build a localised
// user-visible message.
inline constexpr char kErrorObjectClass[] = "error_object_class";
inline constexpr char kErrorMissingProperty[] = "error_missing_property";
inline constexpr char kErrorDiagnostic[] = "error_diagnostic";
inline constexpr char kErrorActual[] = "error_actual";
inline constexpr char kErrorExpected[] = "error_expected";
inline constexpr char kErrorActualType[] = "error_actual_type";
} // namespace qtiva::ipc::playback::key

namespace qtiva::ipc::playback::msg {
inline constexpr char kPlaybackRequest[] = "playback_request";
inline constexpr char kPlaybackResult[] = "playback_result";
} // namespace qtiva::ipc::playback::msg

namespace qtiva::ipc::playback {

// ============================================================================
// Commands
// ============================================================================

enum class Command : int {
    Unknown = 0,
    WaitForCreation = 1,
    WaitFor = 2,
    GetProperty = 3,
    ButtonClick = 4,
    CheckButton = 5,
    SetText = 6,
    GetAppEnv = 7,
    MouseClick = 8,
    MouseDblClick = 9,
    TouchClick = 10,
    TouchDblClick = 11,
    ButtonPress = 12,
    ButtonDblClick = 13,
    MouseAreaPress = 14,
    MouseAreaClick = 15,
    MouseAreaDblClick = 16,
    KeyEvent = 17,
    TriggerAction = 18,
    SelectItem = 19,
    SelectTabItem = 20,
    SelectViewItem = 21,
    SetValue = 22,
    ChangeValue = 23,
    WheelEvent = 24,
    CloseWindow = 25,
    CloseDialog = 26,
    DelegateClick = 27,
    DelegateDblClick = 28,
    ExpandDelegate = 29,
    CollapseDelegate = 30,
    UndoCommand = 31,
    SetSelection = 32,
    ClearSelection = 33,
    TypeText = 34,
    Verify = 35,
    ButtonHold = 36,
    MouseAreaHold = 37,
    MouseHold = 38,
    TouchHold = 39,
    ClickOutside = 40,
    FindDelegate = 41,
    FindDelegates = 42,
    AppLocale = 43,
    AppTranslate = 44,
};

/// QHash<Command, ...> support.
/// The body inlines the same XOR-with-seed scheme that Qt's own qHash(int, uint) uses.
inline uint qHash(Command c, uint seed = 0) noexcept
{
    return uint(static_cast<int>(c)) ^ seed;
}

inline int commandToWire(Command c) noexcept
{
    return static_cast<int>(c);
}

inline Command wireToCommand(int v) noexcept
{
    if (v >= static_cast<int>(Command::Unknown) && v <= static_cast<int>(Command::AppTranslate)) {
        return static_cast<Command>(v);
    }
    Q_UNREACHABLE();
}

inline const char *commandName(Command c) noexcept
{
    switch (c) {
    case Command::WaitForCreation:
        return "waitForCreation";
    case Command::WaitFor:
        return "waitFor";
    case Command::GetProperty:
        return "getProperty";
    case Command::ButtonClick:
        return "buttonClick";
    case Command::CheckButton:
        return "checkButton";
    case Command::SetText:
        return "setText";
    case Command::GetAppEnv:
        return "getAppEnv";
    case Command::MouseClick:
        return "mouseClick";
    case Command::MouseDblClick:
        return "mouseDblClick";
    case Command::TouchClick:
        return "touchClick";
    case Command::TouchDblClick:
        return "touchDblClick";
    case Command::ButtonPress:
        return "buttonPress";
    case Command::ButtonDblClick:
        return "buttonDblClick";
    case Command::MouseAreaPress:
        return "mouseAreaPress";
    case Command::MouseAreaClick:
        return "mouseAreaClick";
    case Command::MouseAreaDblClick:
        return "mouseAreaDblClick";
    case Command::KeyEvent:
        return "keyEvent";
    case Command::TriggerAction:
        return "triggerAction";
    case Command::SelectItem:
        return "selectItem";
    case Command::SelectTabItem:
        return "selectTabItem";
    case Command::SelectViewItem:
        return "selectViewItem";
    case Command::SetValue:
        return "setValue";
    case Command::ChangeValue:
        return "changeValue";
    case Command::WheelEvent:
        return "wheelEvent";
    case Command::CloseWindow:
        return "closeWindow";
    case Command::CloseDialog:
        return "closeDialog";
    case Command::DelegateClick:
        return "delegateClick";
    case Command::DelegateDblClick:
        return "delegateDblClick";
    case Command::ExpandDelegate:
        return "expandDelegate";
    case Command::CollapseDelegate:
        return "collapseDelegate";
    case Command::UndoCommand:
        return "undoCommand";
    case Command::SetSelection:
        return "setSelection";
    case Command::ClearSelection:
        return "clearSelection";
    case Command::TypeText:
        return "typeText";
    case Command::Verify:
        return "verify";
    case Command::ButtonHold:
        return "buttonHold";
    case Command::MouseAreaHold:
        return "mouseAreaHold";
    case Command::MouseHold:
        return "mouseHold";
    case Command::TouchHold:
        return "touchHold";
    case Command::ClickOutside:
        return "clickOutside";
    case Command::FindDelegate:
        return "findDelegate";
    case Command::FindDelegates:
        return "findDelegates";
    case Command::AppLocale:
        return "appLocale";
    case Command::AppTranslate:
        return "appTranslate";
    case Command::Unknown:
        return "unknown";
    }
    Q_UNREACHABLE();
}

// ============================================================================
// Errors
// ============================================================================

enum class Error : int {
    None = 0,
    InvalidRequest = 1,
    UnsupportedCommand = 2,
    ObjectNotFound = 3,
    ObjectNotInteractable = 4,
    PropertyNotFound = 5,
    UnsupportedObject = 6,
    ActionFailed = 7,
    Timeout = 8,
    InternalError = 9,
    UnsupportedEnum = 10,
    VerificationFailed = 11,
    UnsupportedValue = 12,
    InvalidExpectedValue = 13,
};

inline int errorToWire(Error e) noexcept
{
    return static_cast<int>(e);
}

inline Error wireToError(int v) noexcept
{
    if (v >= static_cast<int>(Error::None) && v <= static_cast<int>(Error::InvalidExpectedValue)) {
        return static_cast<Error>(v);
    }
    Q_UNREACHABLE();
}
} // namespace qtiva::ipc::playback

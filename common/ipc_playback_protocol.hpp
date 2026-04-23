#pragma once

namespace qtiva::ipc::playback::key {
inline constexpr char kRequestId[] = "request_id";
inline constexpr char kCommandType[] = "command_type";
inline constexpr char kTimeoutMs[] = "timeout_ms";
inline constexpr char kOk[] = "ok";
inline constexpr char kErrorCode[] = "error_code";
inline constexpr char kErrorMessage[] = "error_message";
inline constexpr char kElapsedMs[] = "elapsed_ms";
inline constexpr char kProperty[] = "property";
inline constexpr char kResult[] = "result";
inline constexpr char kChecked[] = "checked";
inline constexpr char kText[] = "text";
inline constexpr char kVariable[] = "variable";
inline constexpr char kButton[] = "button";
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
inline constexpr char kCells[] = "cells";
inline constexpr char kProgress[] = "progress";
} // namespace qtiva::ipc::playback::key
namespace qtiva::ipc::playback::msg {
inline constexpr char kPlaybackRequest[] = "playback_request";
inline constexpr char kPlaybackResult[] = "playback_result";
} // namespace qtiva::ipc::playback::msg
namespace qtiva::ipc::playback::command {
inline constexpr char kWaitForCreation[] = "wait_for_creation";
inline constexpr char kWaitFor[] = "wait_for";
inline constexpr char kGetProperty[] = "get_property";
inline constexpr char kButtonClick[] = "button_click";
inline constexpr char kCheckButton[] = "check_button";
inline constexpr char kSetText[] = "set_text";
inline constexpr char kGetEnv[] = "get_env";
inline constexpr char kMouseClick[] = "mouse_click";
inline constexpr char kMouseDblClick[] = "mouse_dbl_click";
inline constexpr char kTouchClick[] = "touch_click";
inline constexpr char kTouchDblClick[] = "touch_dbl_click";
inline constexpr char kButtonPress[] = "button_press";
inline constexpr char kButtonDblClick[] = "button_dbl_click";
inline constexpr char kMouseAreaPress[] = "mouse_area_press";
inline constexpr char kMouseAreaClick[] = "mouse_area_click";
inline constexpr char kMouseAreaDblClick[] = "mouse_area_dbl_click";
inline constexpr char kKeyEvent[] = "key_event";
inline constexpr char kTriggerAction[] = "trigger_action";
inline constexpr char kSelectItem[] = "select_item";
inline constexpr char kSelectTabItem[] = "select_tab_item";
inline constexpr char kSelectViewItem[] = "select_view_item";
inline constexpr char kSetValue[] = "set_value";
inline constexpr char kChangeValue[] = "change_value";
inline constexpr char kWheelEvent[] = "wheel_event";
inline constexpr char kCloseWindow[] = "close_window";
inline constexpr char kCloseDialog[] = "close_dialog";
inline constexpr char kDelegateClick[] = "delegate_click";
inline constexpr char kDelegateDblClick[] = "delegate_dbl_click";
inline constexpr char kExpandDelegate[] = "expand_delegate";
inline constexpr char kCollapseDelegate[] = "collapse_delegate";
inline constexpr char kUndoCommand[] = "undo_command";
inline constexpr char kSetSelection[] = "set_selection";
inline constexpr char kClearSelection[] = "clear_selection";
inline constexpr char kSetDelayProgress[] = "set_delay_progress";
} // namespace qtiva::ipc::playback::command
namespace qtiva::ipc::playback::error {
inline constexpr char kInvalidRequest[] = "invalid_request";
inline constexpr char kObjectNotFound[] = "object_not_found";
inline constexpr char kObjectNotInteractable[] = "object_not_interactable";
inline constexpr char kPropertyNotFound[] = "property_not_found";
inline constexpr char kUnsupportedObject[] = "unsupported_object";
inline constexpr char kActionFailed[] = "action_failed";
inline constexpr char kTimeout[] = "timeout";
inline constexpr char kInternalError[] = "internal_error";
} // namespace qtiva::ipc::playback::error

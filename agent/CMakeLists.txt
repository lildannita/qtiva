cmake_minimum_required(VERSION 3.21 FATAL_ERROR)

project(qtiva_agent LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

# By default hiding all symbols
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
# On Windows a SHARED library is a RUNTIME artifact (.dll) plus an
# ARCHIVE artifact (.lib import library); without these the .dll lands
# in the default location and the pack-assembly script can't find it.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
foreach(CFG IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(TOUPPER ${CFG} CFG_UP)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CFG_UP} "${CMAKE_BINARY_DIR}/lib")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG_UP} "${CMAKE_BINARY_DIR}/lib")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CFG_UP} "${CMAKE_BINARY_DIR}/lib")
endforeach()

# Qt built from source - no MaintenanceTool available
set(QT_CREATOR_SKIP_MAINTENANCE_TOOL_PROVIDER ON)

# Qt5_DIR names the Qt of this build, CMAKE_PREFIX_PATH may hold a Qt 6 as well (/usr)
if(NOT Qt5_DIR)
    find_package(Qt6 QUIET CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core
    )
endif()
if(NOT Qt6_FOUND)
    find_package(Qt5 5.15 QUIET CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core
    )
endif()

# Platform
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_PLATFORM "linux")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(_PLATFORM "macos")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(_PLATFORM "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(_PLATFORM "android")
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

set(IS_ANDROID_QT5 OFF)

if(Qt6_FOUND)
    set(QT_VERSION_MAJOR 6)
    message(STATUS "Found Qt 6 (${Qt6_VERSION})")
    find_package(Qt6 REQUIRED CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core Widgets Quick Network Test
    )
    set(_QT_VERSION "${Qt6_VERSION}")
elseif(Qt5_FOUND)
    set(QT_VERSION_MAJOR 5)
    message(STATUS "Found Qt 5 (${Qt5_VERSION})")
    find_package(Qt5 5.15 REQUIRED CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core Widgets Quick Network Test
    )
    if(_PLATFORM STREQUAL "android")
        set(IS_ANDROID_QT5 ON)
        find_package(Qt5 5.15 REQUIRED CONFIG
            PATHS "${CMAKE_PREFIX_PATH}"
            NO_DEFAULT_PATH
            COMPONENTS AndroidExtras
        )
    endif()
    set(_QT_VERSION "${Qt5_VERSION}")
else()
    message(FATAL_ERROR "Qt not found")
endif()

# Architecture
if(_PLATFORM STREQUAL "android")
    if(NOT ANDROID_ABI)
        message(FATAL_ERROR "ANDROID_ABI is not set for Android build")
    endif()
    set(_ARCH "${ANDROID_ABI}")
else()
    # Desktop: normalize CMAKE_SYSTEM_PROCESSOR
    set(_RAW_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    string(TOLOWER "${_RAW_ARCH}" _RAW_ARCH_LOWER)
    if(_RAW_ARCH_LOWER MATCHES "^(x86_64|amd64)$")
        set(_ARCH "x86_64")
    elseif(_RAW_ARCH_LOWER MATCHES "^(aarch64|arm64)$")
        set(_ARCH "arm64")
    else()
        set(_ARCH "${_RAW_ARCH_LOWER}")
    endif()
endif()

# Qt version tag: qt{major}{minor}
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)" _QT_VER_MATCH "${_QT_VERSION}")
set(_QT_TAG "qt${CMAKE_MATCH_1}${CMAKE_MATCH_2}")

set(_LIB_SUFFIX "${_PLATFORM}-${_ARCH}-${_QT_TAG}")
message(STATUS "Agent library suffix: ${_LIB_SUFFIX}")

set(agent_MOC_HEADERS
    probe/Agent.hpp
    probe/AgentInitializer.hpp
    ipc/IpcClient.hpp
    ipc/IpcTransport.hpp
    record/WatchDogs.hpp
    record/WheelAggregator.hpp
    record/QuickAnalyzer.hpp
    record/WidgetAnalyzer.hpp
    record/ActionRecorder.hpp
    verification/HighlightOverlay.hpp
    verification/VerificationController.hpp
    playback/PlaybackDispatcher.hpp
    playback/GuiBridge.hpp
    playback/ModelWatcher.hpp
)
set(agent_HEADERS
    common/ipc_protocol.hpp
    common/ipc_playback_protocol.hpp
    common/change_type.hpp
    utils/meta_enum.hpp
    utils/object_path.hpp
    utils/property_serializer.hpp
    utils/property_value.hpp
    utils/qt_compat.hpp
    utils/quick_popups.hpp
    utils/table_view_cells.hpp
    probe/AgentGuard.hpp
    probe/LaunchEnv.hpp
    probe/Watchdog.hpp
    record/action_builder.hpp
    record/analyzer_utils.hpp
    record/EventDedup.hpp
    record/RecordTypes.hpp
    verification/tree_builder.hpp
    verification/selection.hpp
    playback/accessibility.hpp
    playback/ActionOutcome.hpp
    playback/LiveTarget.hpp
    playback/handlers/class_check.hpp
    playback/handlers/property_writer.hpp
    playback/handlers/ActionHandler.hpp
    playback/handlers/WaitForHandlers.hpp
    playback/handlers/ButtonHandlers.hpp
    playback/handlers/MouseHandlers.hpp
    playback/handlers/MouseAreaHandlers.hpp
    playback/handlers/TouchHandlers.hpp
    playback/handlers/ItemSelectorHandlers.hpp
    playback/handlers/TextHandlers.hpp
    playback/handlers/ValueHandlers.hpp
    playback/handlers/MetaHandlers.hpp
    playback/handlers/WindowHandlers.hpp
    playback/handlers/view_cell.hpp
    playback/handlers/DelegateHandlers.hpp
    playback/handlers/ViewSelectionHandlers.hpp
    playback/handlers/TriggerActionHandler.hpp
    playback/gestures/gesture_target.hpp
    playback/gestures/mouse_gesture.hpp
    playback/gestures/touch_gesture.hpp
    playback/gestures/keyboard_gesture.hpp
    playback/gestures/scroll_gesture.hpp
)
set(agent_SOURCES
    utils/meta_enum.cpp
    utils/object_path.cpp
    utils/property_serializer.cpp
    utils/property_value.cpp
    utils/quick_popups.cpp
    utils/table_view_cells.cpp
    probe/AgentInitializer.cpp
    probe/AgentGuard.cpp
    probe/LaunchEnv.cpp
    probe/Watchdog.cpp
    probe/Agent.cpp
    probe/hooks.cpp
    ipc/IpcClient.cpp
    ipc/IpcTransport.cpp
    record/action_builder.cpp
    record/analyzer_utils.cpp
    record/EventDedup.cpp
    record/RecordTypes.cpp
    record/WatchDogs.cpp
    record/WheelAggregator.cpp
    record/QuickAnalyzer.cpp
    record/WidgetAnalyzer.cpp
    record/ActionRecorder.cpp
    verification/tree_builder.cpp
    verification/selection.cpp
    verification/HighlightOverlay.cpp
    verification/VerificationController.cpp
    playback/PlaybackDispatcher.cpp
    playback/GuiBridge.cpp
    playback/ModelWatcher.cpp
    playback/accessibility.cpp
    playback/ActionOutcome.cpp
    playback/handlers/class_check.cpp
    playback/handlers/property_writer.cpp
    playback/handlers/ButtonHandlers.cpp
    playback/handlers/MouseHandlers.cpp
    playback/handlers/MouseAreaHandlers.cpp
    playback/handlers/TouchHandlers.cpp
    playback/handlers/ItemSelectorHandlers.cpp
    playback/handlers/TextHandlers.cpp
    playback/handlers/ValueHandlers.cpp
    playback/handlers/MetaHandlers.cpp
    playback/handlers/WindowHandlers.cpp
    playback/handlers/view_cell.cpp
    playback/handlers/DelegateHandlers.cpp
    playback/handlers/ViewSelectionHandlers.cpp
    playback/handlers/TriggerActionHandler.cpp
    playback/gestures/gesture_target.cpp
    playback/gestures/mouse_gesture.cpp
    playback/gestures/touch_gesture.cpp
    playback/gestures/keyboard_gesture.cpp
    playback/gestures/scroll_gesture.cpp
)
if(_PLATFORM STREQUAL "android")
    list(APPEND agent_MOC_HEADERS
        ipc/AbstractSocketListener.hpp
    )
    list(APPEND agent_SOURCES
        ipc/AbstractSocketListener.cpp
    )
endif()

if(QT_VERSION_MAJOR EQUAL 6)
    qt6_wrap_cpp(agent_GENERATED ${agent_MOC_HEADERS})
elseif(QT_VERSION_MAJOR EQUAL 5)
    qt5_wrap_cpp(agent_GENERATED ${agent_MOC_HEADERS})
else()
    message(FATAL_ERROR "Unknown Qt major version: ${QT_VERSION_MAJOR}")
endif()

# Agent shared library
add_library(qtiva_agent SHARED
    ${agent_GENERATED}
    ${agent_MOC_HEADERS}
    ${agent_HEADERS}
    ${agent_SOURCES}
)

target_link_libraries(qtiva_agent PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::CorePrivate # needed for <private/qhooks_p.h>
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Test
)
if(IS_ANDROID_QT5)
    target_link_libraries(qtiva_agent PRIVATE Qt5::AndroidExtras)
endif()

# Output: [lib]qtiva-agent.{ext} (platform/arch/Qt version is encoded in the
# pack directory name, not the library name)
set_target_properties(qtiva_agent PROPERTIES
    OUTPUT_NAME "qtiva-agent"
)
if(IS_ANDROID_QT5)
    # Qt5 Android appends _<ABI> to SUFFIX - override it
    set_target_properties(qtiva_agent PROPERTIES SUFFIX ".so")
endif()
if(WIN32)
    # MSVC's default DLL name has no prefix (-> qtiva-agent.dll), MinGW
    # produces libqtiva-agent.dll. The Rust pack code in qtiva_pack expects
    # libqtiva-agent.dll on Windows for either toolchain, so force the
    # "lib" prefix here.
    set_target_properties(qtiva_agent PROPERTIES PREFIX "lib")
endif()

target_include_directories(qtiva_agent PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

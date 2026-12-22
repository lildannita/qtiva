cmake_minimum_required(VERSION 3.21 FATAL_ERROR)

project(qtiva)

# TODO: uncomment, when first release will be ready
# set(QTIVA_VERSION_MAJOR )
# set(QTIVA_VERSION_MINOR )
# set(QTIVA_VERSION_PATCH )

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

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

# --- Qt ---
# The daemon builds with Qt 5.15 or Qt >= 6.5
set(QT_MIN_VERSION 5.15)
set(QT6_MIN_VERSION 6.5)
include(qt_installs)
find_package(QtivaDaemonQt NAMES ${QTIVA_DAEMON_QT_NAMES} REQUIRED COMPONENTS Core)
set(QTIVA_DAEMON_QT_VERSION "${QtivaDaemonQt_VERSION}")
set(QTIVA_DAEMON_QT_MAJOR "${QtivaDaemonQt_VERSION_MAJOR}")
if(QTIVA_DAEMON_QT_VERSION VERSION_LESS QT_MIN_VERSION
   OR (QTIVA_DAEMON_QT_MAJOR EQUAL 6 AND QTIVA_DAEMON_QT_VERSION VERSION_LESS QT6_MIN_VERSION))
    message(FATAL_ERROR
        "The daemon needs Qt ${QT_MIN_VERSION} or Qt >= ${QT6_MIN_VERSION}, "
        "found ${QTIVA_DAEMON_QT_VERSION}")
endif()
find_package(Qt${QTIVA_DAEMON_QT_MAJOR} REQUIRED COMPONENTS Core Widgets Network Qml)
qtiva_check_host_qt("${Qt${QTIVA_DAEMON_QT_MAJOR}_DIR}" "${QTIVA_DAEMON_QT_VERSION}")

# --- Rust ---
include(rust_cargo)

set(QTIVA_FLAPIGEN_RESULT_DIR "${PROJECT_BINARY_DIR}")
set(QTIVA_FLAPIGEN_BRIDGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rust/qtiva_bridge")
set(QTIVA_FLAPIGEN_DEPS
    "${QTIVA_FLAPIGEN_BRIDGE_DIR}/src/cpp_glue.rs.in"
    "${QTIVA_FLAPIGEN_BRIDGE_DIR}/src/enums.rs.in"
    "${QTIVA_FLAPIGEN_BRIDGE_DIR}/src/error.rs.in"
    "${QTIVA_FLAPIGEN_BRIDGE_DIR}/build.rs"
    "${QTIVA_FLAPIGEN_BRIDGE_DIR}/Cargo.toml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.lock"
)

build_library_with_cargo_and_flapigen(
    RUST_BUILD_CWD "${QTIVA_FLAPIGEN_BRIDGE_DIR}"
    LIB_NAME qtiva_rust
    HEADERS_OUT_DIR "${QTIVA_FLAPIGEN_RESULT_DIR}"
    FLAPIGEN_SRCS ${QTIVA_FLAPIGEN_DEPS}
)

set(qtiva_MOC_HEADERS
    src/app/AppManager.hpp
    src/app/AppInstance.hpp
    src/ipc/IpcConnection.hpp
    src/ipc/IpcConnector.hpp
    src/record/RecordController.hpp
    src/record/ApplicationsPanel.hpp
    src/record/RunningAppRow.hpp
    src/record/VerificationsPanel.hpp
    src/record/CommentsPanel.hpp
    src/utils/QtivaStackWidget.hpp
    src/playback/JsBridge.hpp
)
set(qtiva_HEADERS
    src/common/ipc_protocol.hpp
    src/common/ipc_playback_protocol.hpp
    src/common/change_type.hpp
    src/utils/result.hpp
    src/utils/user_log.hpp
    src/record/Style.hpp
    src/playback/ActionRunner.hpp
    src/playback/PlaybackController.hpp
    src/playback/PlaybackError.hpp
    src/playback/ScriptRunner.hpp
)
set(qtiva_SOURCES
    src/utils/user_log.cpp
    src/app/AppManager.cpp
    src/app/AppInstance.cpp
    src/ipc/IpcConnection.cpp
    src/ipc/IpcConnector.cpp
    src/record/RecordController.cpp
    src/record/ApplicationsPanel.cpp
    src/record/RunningAppRow.cpp
    src/record/VerificationsPanel.cpp
    src/record/CommentsPanel.cpp
    src/playback/ActionRunner.cpp
    src/playback/PlaybackController.cpp
    src/playback/ScriptRunner.cpp
    src/playback/JsBridge.cpp
    src/playback/PlaybackError.cpp
    src/CoreError.cpp
    src/main.cpp
)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    list(APPEND qtiva_MOC_HEADERS
        src/app/WindowsInjector.hpp
    )
    list(APPEND qtiva_SOURCES
        src/app/WindowsInjector.cpp
    )
endif()

qt_wrap_cpp(qtiva_GENERATED ${qtiva_MOC_HEADERS})
qt_add_resources(qtiva_GENERATED resources/icons.qrc)
add_executable(qtiva_daemon
    ${qtiva_GENERATED}
    ${qtiva_MOC_HEADERS}
    ${qtiva_HEADERS}
    ${qtiva_SOURCES}
)
set_target_properties(qtiva_daemon PROPERTIES
    OUTPUT_NAME "qtiva"
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
)
target_link_libraries(qtiva_daemon PRIVATE
    Qt${QTIVA_DAEMON_QT_MAJOR}::Core
    Qt${QTIVA_DAEMON_QT_MAJOR}::Widgets
    Qt${QTIVA_DAEMON_QT_MAJOR}::Network
    Qt${QTIVA_DAEMON_QT_MAJOR}::Qml
    qtiva_rust
)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(qtiva_daemon PRIVATE ntdll)
endif()
target_include_directories(qtiva_daemon PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_custom_target(qtiva)
add_dependencies(qtiva qtiva_daemon)

include(multibuild_args)

# --- Agents ---
include(agents)
add_dependencies(qtiva qtiva_agents)

# --- Test applications ---
option(QTIVA_BUILD_TEST_APPS "Build test applications for all available Qt installations" OFF)
if(QTIVA_BUILD_TEST_APPS)
    include(test_apps)
    add_dependencies(qtiva qtiva_test_apps)
endif()

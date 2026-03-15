set(QTIVA_QT_INSTALLS_DIR "" CACHE PATH "Root directory containing Qt installations")

# Resolve test_apps output dir: builds/../test_apps => builds/test_apps
# (assumes CMAKE_BINARY_DIR is something like builds/desktop)
get_filename_component(_BUILDS_ROOT "${CMAKE_BINARY_DIR}" DIRECTORY)
set(QTIVA_TEST_APPS_BUILD_DIR "${_BUILDS_ROOT}/test_apps"
    CACHE PATH "Output directory for test app builds")
get_filename_component(QTIVA_TEST_APPS_BUILD_DIR
    "${QTIVA_TEST_APPS_BUILD_DIR}" ABSOLUTE)
unset(_BUILDS_ROOT)

if(NOT QTIVA_QT_INSTALLS_DIR)
    message(FATAL_ERROR "QTIVA_QT_INSTALLS_DIR must be set.")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(_TEST_APPS_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_apps")

# Generate C++ header with the path to built test apps
configure_file(
    "${_TEST_APPS_SRC_DIR}/test_apps_config.hpp.in"
    "${PROJECT_BINARY_DIR}/generated/test_apps_config.hpp"
    @ONLY
)

# Stamp file: rebuild only when sources change
set(_TEST_APPS_STAMP "${QTIVA_TEST_APPS_BUILD_DIR}/.build_stamp")
file(GLOB_RECURSE _TEST_APPS_SOURCES
    CONFIGURE_DEPENDS
    "${_TEST_APPS_SRC_DIR}/*"
)

# Android SDK
set(_DEFAULT_ANDROID_SDK "")
if(NOT QTIVA_ANDROID_SDK)
    if(DEFINED ENV{ANDROID_HOME})
        set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_HOME}")
    elseif(DEFINED ENV{ANDROID_SDK})
        set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_SDK}")
    elseif(DEFINED ENV{ANDROID_SDK_ROOT})
        set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_SDK_ROOT}")
    endif()
else()
    set(_DEFAULT_ANDROID_SDK "${QTIVA_ANDROID_SDK}")
endif()

# Android NDK
set(_DEFAULT_ANDROID_NDK "")
if(NOT QTIVA_ANDROID_NDK)
    if(DEFINED ENV{ANDROID_NDK})
        set(_DEFAULT_ANDROID_NDK "$ENV{ANDROID_NDK}")
    endif()
else()
    set(_DEFAULT_ANDROID_NDK "${QTIVA_ANDROID_NDK}")
endif()

# Java
set(_DEFAULT_JAVA_HOME "")
if(NOT QTIVA_JAVA_HOME)
    if(DEFINED ENV{JAVA_HOME})
        set(_DEFAULT_JAVA_HOME "$ENV{JAVA_HOME}")
    endif()
else()
    set(_DEFAULT_JAVA_HOME "${QTIVA_JAVA_HOME}")
endif()

set(QTIVA_ANDROID_SDK "${_DEFAULT_ANDROID_SDK}" CACHE PATH "Android SDK path")
set(QTIVA_ANDROID_NDK "${_DEFAULT_ANDROID_NDK}" CACHE PATH "Android NDK path")
set(QTIVA_JAVA_HOME "${_DEFAULT_JAVA_HOME}" CACHE PATH "Java home path")

unset(_DEFAULT_ANDROID_SDK)
unset(_DEFAULT_ANDROID_NDK)
unset(_DEFAULT_JAVA_HOME)

set(_ANDROID_ARGS "")
if(QTIVA_ANDROID_SDK)
    list(APPEND _ANDROID_ARGS "--android-sdk" "${QTIVA_ANDROID_SDK}")
endif()
if(QTIVA_ANDROID_NDK)
    list(APPEND _ANDROID_ARGS "--android-ndk" "${QTIVA_ANDROID_NDK}")
endif()
if(QTIVA_JAVA_HOME)
    list(APPEND _ANDROID_ARGS "--java-home" "${QTIVA_JAVA_HOME}")
endif()

# Custom command: invoke the Python build script
add_custom_command(
    OUTPUT "${_TEST_APPS_STAMP}"
    COMMAND ${Python3_EXECUTABLE}
        "${_TEST_APPS_SRC_DIR}/build-test-apps.py"
        --qt-installs-dir "${QTIVA_QT_INSTALLS_DIR}"
        --output-dir "${QTIVA_TEST_APPS_BUILD_DIR}"
        --source-dir "${_TEST_APPS_SRC_DIR}"
        # --force
        ${_ANDROID_ARGS}
    COMMAND ${CMAKE_COMMAND} -E touch "${_TEST_APPS_STAMP}"
    DEPENDS ${_TEST_APPS_SOURCES}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building test applications for all Qt versions..."
    USES_TERMINAL
)
add_custom_target(build_test_apps ALL DEPENDS "${_TEST_APPS_STAMP}")

message(STATUS "Test apps enabled. Output: ${QTIVA_TEST_APPS_BUILD_DIR}")

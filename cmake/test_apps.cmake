# Test apps build output: {CMAKE_BINARY_DIR}/test_apps
set(QTIVA_TEST_APPS_BUILD_DIR "${CMAKE_BINARY_DIR}/test_apps"
    CACHE PATH "Output directory for test app builds")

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

# Custom command: invoke the Python build script
add_custom_command(
    OUTPUT "${_TEST_APPS_STAMP}"
    COMMAND ${Python3_EXECUTABLE}
        "${QTIVA_TOOLS_DIR}/build-test-apps.py"
        --output-dir "${QTIVA_TEST_APPS_BUILD_DIR}"
        --source-dir "${_TEST_APPS_SRC_DIR}"
        ${QTIVA_MULTIBUILD_ARGS}
    COMMAND ${CMAKE_COMMAND} -E touch "${_TEST_APPS_STAMP}"
    DEPENDS ${_TEST_APPS_SOURCES} "${QTIVA_QT_INSTALLS_FILE}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building test applications for all Qt versions..."
    USES_TERMINAL
)
add_custom_target(build_test_apps ALL DEPENDS "${_TEST_APPS_STAMP}")

message(STATUS "Test apps enabled. Output: ${QTIVA_TEST_APPS_BUILD_DIR}")

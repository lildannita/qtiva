# Qt installations for the daemon, the agents and the test apps.
#
# Installations are recognised by their contents, not by directory names
# (rules: tools/buildlib/qt.py):
#   QTIVA_DAEMON_QT_DIR  Qt for the daemon
#   QTIVA_AGENT_QT_DIRS  Qt for the agents and the test apps: Qt installations and directories
#                        searched recursively for them; the listed installations win
# Both fall back to the environment variable of the same name (a path list with the platform
# separator, like PATH). Without QTIVA_AGENT_QT_DIRS the only installation is the daemon Qt.
# Where one directory holds both Qt 5 and Qt 6 (/usr), <prefix>/lib/cmake/Qt<major> names one
# of them in both variables.
#
# Qt for the daemon, in order: the Qt already loaded by the project that embeds qtiva,
# QTIVA_DAEMON_QT_DIR, the Qt Creator kit (QT_QMAKE_EXECUTABLE, then CMAKE_PREFIX_PATH), the
# highest suitable Qt from QTIVA_AGENT_QT_DIRS. The choice is made once, in tools/find-qt.py.
#
# Requires QT_MIN_VERSION and QT6_MIN_VERSION. Sets QTIVA_QT_INSTALLS_FILE, QTIVA_TOOLS_DIR,
# QTIVA_DAEMON_QT_MAJOR and Qt<major>_DIR, so that find_package() takes exactly the daemon Qt.

option(QTIVA_BUILD_DESKTOP_AGENTS "Build desktop agents/test apps in multi-Qt helper targets" ON)
option(QTIVA_BUILD_ANDROID_AGENTS "Build Android agents/test apps in multi-Qt helper targets" OFF)

set(QTIVA_DAEMON_QT_DIR "" CACHE PATH "Qt installation for the daemon")
set(QTIVA_AGENT_QT_DIRS "" CACHE STRING
    "Qt installations for the agents, or directories searched for them")
set(QTIVA_ANDROID_ABIS "arm64-v8a;x86_64" CACHE STRING "Android ABIs to build")
set(QTIVA_ANDROID_API_LEVEL "24" CACHE STRING "Android native API level")

set(QTIVA_TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tools")
set(QTIVA_QT_INSTALLS_FILE "${PROJECT_BINARY_DIR}/qtiva_qt_installs.json")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# CMake variable if set, otherwise the environment variable of the same name.
function(_qtiva_var_or_env OUT_VAR NAME)
    if(NOT "${${NAME}}" STREQUAL "")
        set(_value "${${NAME}}")
    elseif(DEFINED ENV{${NAME}})
        cmake_path(CONVERT "$ENV{${NAME}}" TO_CMAKE_PATH_LIST _value NORMALIZE)
    else()
        set(_value "")
    endif()
    set(${OUT_VAR} "${_value}" PARENT_SCOPE)
endfunction()

_qtiva_var_or_env(_qtiva_agent_qt_dirs QTIVA_AGENT_QT_DIRS)
_qtiva_var_or_env(_qtiva_daemon_qt_dir QTIVA_DAEMON_QT_DIR)

# CMake cannot load two Qt versions into one project
set(_qtiva_project_qt "")
if(TARGET Qt5::Core AND TARGET Qt6::Core)
    message(FATAL_ERROR
        "The project that embeds qtiva has loaded both Qt 5 (${Qt5Core_DIR}) and "
        "Qt 6 (${Qt6Core_DIR}): the daemon cannot be built with either of them.")
endif()
foreach(_major IN ITEMS 5 6)
    if(TARGET Qt${_major}::Core)
        get_filename_component(_qtiva_project_qt "${Qt${_major}Core_DIR}/../Qt${_major}" REALPATH)
    endif()
endforeach()

# --- Discovery ---
set(_qtiva_find_qt_args "")
foreach(_dir IN LISTS _qtiva_agent_qt_dirs)
    list(APPEND _qtiva_find_qt_args --qt-dir "${_dir}")
endforeach()
foreach(_dir IN LISTS CMAKE_PREFIX_PATH)
    list(APPEND _qtiva_find_qt_args --prefix-path "${_dir}")
endforeach()
string(JOIN "," _qtiva_android_abis ${QTIVA_ANDROID_ABIS})
list(APPEND _qtiva_find_qt_args --android-abis "${_qtiva_android_abis}")
if(NOT QTIVA_BUILD_DESKTOP_AGENTS)
    list(APPEND _qtiva_find_qt_args --skip-desktop)
endif()
if(NOT QTIVA_BUILD_ANDROID_AGENTS)
    list(APPEND _qtiva_find_qt_args --skip-android)
endif()

execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${QTIVA_TOOLS_DIR}/find-qt.py"
        ${_qtiva_find_qt_args}
        "--project-qt=${_qtiva_project_qt}"
        "--daemon-qt-dir=${_qtiva_daemon_qt_dir}"
        "--qmake=${QT_QMAKE_EXECUTABLE}"
        --daemon-min-versions "${QT_MIN_VERSION}" "${QT6_MIN_VERSION}"
        --output "${QTIVA_QT_INSTALLS_FILE}"
    RESULT_VARIABLE _qtiva_find_qt_result
)
if(NOT _qtiva_find_qt_result EQUAL 0)
    message(FATAL_ERROR "Qt discovery failed, see the messages above.")
endif()

# --- Qt for the daemon ---
file(READ "${QTIVA_QT_INSTALLS_FILE}" _qtiva_qt_installs_json)
string(JSON _qtiva_daemon_qt GET "${_qtiva_qt_installs_json}" daemon path)
string(JSON _qtiva_daemon_qt_version GET "${_qtiva_qt_installs_json}" daemon version)
string(JSON _qtiva_daemon_qt_cmake_dir GET "${_qtiva_qt_installs_json}" daemon cmake_dir)
string(REGEX MATCH "^[0-9]+" QTIVA_DAEMON_QT_MAJOR "${_qtiva_daemon_qt_version}")

# find_package() takes a cached <Package>_DIR as it is. Qt<major>_DIR is set here, but the
# modules (Qt5Core_DIR, Qt5Gui_DIR, ...) are cached one by one and may come from another Qt.
if(Qt${QTIVA_DAEMON_QT_MAJOR}Core_DIR)
    get_filename_component(_cached
        "${Qt${QTIVA_DAEMON_QT_MAJOR}Core_DIR}/../Qt${QTIVA_DAEMON_QT_MAJOR}" REALPATH)
    get_filename_component(_chosen "${_qtiva_daemon_qt_cmake_dir}" REALPATH)
    if(NOT _cached STREQUAL _chosen)
        message(FATAL_ERROR
            "The daemon Qt is ${_chosen}, but the build directory was configured with ${_cached}. "
            "Use a clean build directory.")
    endif()
endif()

set(Qt${QTIVA_DAEMON_QT_MAJOR}_DIR "${_qtiva_daemon_qt_cmake_dir}")
list(PREPEND CMAKE_PREFIX_PATH "${_qtiva_daemon_qt}")

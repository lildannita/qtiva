# Qt installations for the daemon, the agents and the test apps.
#
# Installations are recognised by their contents, not by directory names
# (rules: tools/buildlib/qt.py):
#   QTIVA_QT_SEARCH_DIRS  roots searched recursively for Qt installations
#   QTIVA_QT_DIRS         explicit Qt installations, they win over search results
#   QTIVA_HOST_QT_DIR     Qt for the daemon
# Each of them falls back to the environment variable of the same name
# (a path list with the platform separator, like PATH). Without the first two, the only
# installation is the daemon Qt. Where one directory holds both Qt 5 and Qt 6 (/usr),
# <prefix>/lib/cmake/Qt<major> names one of them in QTIVA_QT_DIRS and QTIVA_HOST_QT_DIR.
#
# Qt for the daemon, in order: the Qt already loaded by the project that embeds qtiva,
# QTIVA_HOST_QT_DIR, then CMAKE_PREFIX_PATH / Qt6_DIR / Qt5_DIR (e.g. a Qt Creator kit),
# then the highest found desktop Qt >= QT_MIN_VERSION.
#
# Requires QT_MIN_VERSION. Sets QTIVA_QT_INSTALLS_FILE, QTIVA_TOOLS_DIR and
# QTIVA_DAEMON_QT_NAMES (for find_package) and prepends the daemon Qt to CMAKE_PREFIX_PATH
# when it has to be chosen here.
# Call qtiva_check_host_qt() after find_package() of the daemon Qt.

option(QTIVA_BUILD_DESKTOP "Build desktop agents/test apps in multi-Qt helper targets" ON)
option(QTIVA_BUILD_ANDROID "Build Android agents/test apps in multi-Qt helper targets" OFF)

set(QTIVA_QT_SEARCH_DIRS "" CACHE STRING "Directories searched recursively for Qt installations")
set(QTIVA_QT_DIRS "" CACHE STRING "Explicit Qt installations (win over search results)")
set(QTIVA_HOST_QT_DIR "" CACHE PATH "Qt installation for the daemon")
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

function(_qtiva_is_qt_install OUT_VAR DIR)
    if(EXISTS "${DIR}/lib/cmake/Qt6/Qt6Config.cmake" OR EXISTS "${DIR}/lib/cmake/Qt5/Qt5Config.cmake")
        set(${OUT_VAR} TRUE PARENT_SCOPE)
    else()
        set(${OUT_VAR} FALSE PARENT_SCOPE)
    endif()
endfunction()

# <prefix>/lib/cmake/Qt<major> -> prefix and major; for a plain prefix the major is empty.
function(_qtiva_split_qt_dir OUT_PREFIX OUT_MAJOR DIR)
    if(DIR MATCHES "^(.+)/lib/cmake/Qt([56])/?$")
        set(${OUT_PREFIX} "${CMAKE_MATCH_1}" PARENT_SCOPE)
        set(${OUT_MAJOR} "${CMAKE_MATCH_2}" PARENT_SCOPE)
    else()
        set(${OUT_PREFIX} "${DIR}" PARENT_SCOPE)
        set(${OUT_MAJOR} "" PARENT_SCOPE)
    endif()
endfunction()

_qtiva_var_or_env(_qtiva_search_dirs QTIVA_QT_SEARCH_DIRS)
_qtiva_var_or_env(_qtiva_qt_dirs QTIVA_QT_DIRS)
_qtiva_var_or_env(_qtiva_host_qt QTIVA_HOST_QT_DIR)
_qtiva_split_qt_dir(_qtiva_host_qt_dir _qtiva_host_qt_major "${_qtiva_host_qt}")
set(QTIVA_HOST_QT_SOURCE "QTIVA_HOST_QT_DIR")

# CMake cannot load two Qt versions into one project
set(_qtiva_project_qt "")
foreach(_major IN ITEMS 6 5)
    if(TARGET Qt${_major}::Core)
        get_filename_component(_qtiva_project_qt "${Qt${_major}Core_DIR}/../Qt${_major}" ABSOLUTE)
        break()
    endif()
endforeach()
if(_qtiva_project_qt)
    _qtiva_split_qt_dir(_project_qt_dir _project_qt_major "${_qtiva_project_qt}")
    if(_qtiva_host_qt)
        file(REAL_PATH "${_project_qt_dir}" _project_real)
        file(REAL_PATH "${_qtiva_host_qt_dir}" _host_real)
        if(NOT _project_real STREQUAL _host_real
           OR (_qtiva_host_qt_major AND NOT _qtiva_host_qt_major EQUAL _project_qt_major))
            message(FATAL_ERROR
                "QTIVA_HOST_QT_DIR=${_qtiva_host_qt}, but the project that embeds qtiva has "
                "already loaded Qt from ${_qtiva_project_qt}. Unset QTIVA_HOST_QT_DIR (CMake or "
                "environment variable): the daemon is built with the Qt of the project.")
        endif()
    endif()
    set(_qtiva_host_qt "${_qtiva_project_qt}")
    set(_qtiva_host_qt_dir "${_project_qt_dir}")
    set(_qtiva_host_qt_major "${_project_qt_major}")
    set(QTIVA_HOST_QT_SOURCE "loaded by the embedding project")
endif()

if(_qtiva_host_qt_major)
    set(QTIVA_DAEMON_QT_NAMES Qt${_qtiva_host_qt_major})
else()
    set(QTIVA_DAEMON_QT_NAMES Qt6 Qt5)
endif()

# Qt from CMAKE_PREFIX_PATH (e.g. a Qt Creator kit, or the project that embeds qtiva)
set(_qtiva_prefix_qt "")
foreach(_dir IN LISTS CMAKE_PREFIX_PATH)
    _qtiva_is_qt_install(_is_qt "${_dir}")
    if(_is_qt)
        set(_qtiva_prefix_qt "${_dir}")
        break()
    endif()
endforeach()

# No Qt list given: agents and test apps for the daemon Qt only
if(NOT _qtiva_search_dirs AND NOT _qtiva_qt_dirs)
    if(_qtiva_host_qt)
        set(_qtiva_qt_dirs "${_qtiva_host_qt}")
    elseif(_qtiva_prefix_qt)
        set(_qtiva_qt_dirs "${_qtiva_prefix_qt}")
    elseif(Qt6_DIR OR Qt5_DIR)
        # Qt found by the embedding project before qtiva: <Qt>/lib/cmake/Qt<major>
        if(Qt6_DIR)
            set(_qt_cmake_dir "${Qt6_DIR}")
        else()
            set(_qt_cmake_dir "${Qt5_DIR}")
        endif()
        get_filename_component(_qtiva_qt_dirs "${_qt_cmake_dir}/../../.." REALPATH)
    else()
        message(FATAL_ERROR
            "No Qt installations given: set QTIVA_QT_SEARCH_DIRS and/or QTIVA_QT_DIRS, "
            "QTIVA_HOST_QT_DIR, a Qt in CMAKE_PREFIX_PATH or Qt5_DIR / Qt6_DIR.")
    endif()
    message(STATUS "qtiva: no Qt list given, using the daemon Qt: ${_qtiva_qt_dirs}")
endif()

# --- Discovery ---
set(_qtiva_find_qt_args "")
foreach(_dir IN LISTS _qtiva_search_dirs)
    list(APPEND _qtiva_find_qt_args --qt-search-dir "${_dir}")
endforeach()
foreach(_dir IN LISTS _qtiva_qt_dirs)
    list(APPEND _qtiva_find_qt_args --qt-dir "${_dir}")
endforeach()
string(JOIN "," _qtiva_android_abis ${QTIVA_ANDROID_ABIS})
list(APPEND _qtiva_find_qt_args --android-abis "${_qtiva_android_abis}")
if(NOT QTIVA_BUILD_DESKTOP)
    list(APPEND _qtiva_find_qt_args --skip-desktop)
endif()
if(NOT QTIVA_BUILD_ANDROID)
    list(APPEND _qtiva_find_qt_args --skip-android)
endif()

execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${QTIVA_TOOLS_DIR}/find-qt.py"
        ${_qtiva_find_qt_args}
        --host-min-version "${QT_MIN_VERSION}"
        --output "${QTIVA_QT_INSTALLS_FILE}"
    RESULT_VARIABLE _qtiva_find_qt_result
)
if(NOT _qtiva_find_qt_result EQUAL 0)
    message(FATAL_ERROR "Qt discovery failed, see the messages above.")
endif()

file(READ "${QTIVA_QT_INSTALLS_FILE}" _qtiva_qt_installs_json)
string(JSON _qtiva_host_default GET "${_qtiva_qt_installs_json}" host_default)

# --- Qt for the daemon ---
if(_qtiva_host_qt_dir)
    _qtiva_is_qt_install(_is_qt "${_qtiva_host_qt_dir}")
    if(NOT _is_qt)
        message(FATAL_ERROR "QTIVA_HOST_QT_DIR is not a Qt installation: ${_qtiva_host_qt_dir}")
    endif()
    if(_qtiva_prefix_qt AND NOT _qtiva_project_qt)
        file(REAL_PATH "${_qtiva_prefix_qt}" _prefix_real)
        file(REAL_PATH "${_qtiva_host_qt_dir}" _host_real)
        if(NOT _prefix_real STREQUAL _host_real)
            message(WARNING
                "CMAKE_PREFIX_PATH points to Qt at ${_qtiva_prefix_qt}, "
                "but the daemon is built with QTIVA_HOST_QT_DIR=${_qtiva_host_qt_dir}.")
        endif()
    endif()
    list(PREPEND CMAKE_PREFIX_PATH "${_qtiva_host_qt_dir}")
    set(_qtiva_daemon_qt "${_qtiva_host_qt_dir}")
elseif(_qtiva_prefix_qt)
    set(QTIVA_HOST_QT_SOURCE "CMAKE_PREFIX_PATH")
    set(_qtiva_daemon_qt "${_qtiva_prefix_qt}")
elseif(Qt6_DIR)
    set(QTIVA_HOST_QT_SOURCE "cached Qt6_DIR")
elseif(Qt5_DIR)
    set(QTIVA_HOST_QT_SOURCE "cached Qt5_DIR")
elseif(_qtiva_host_default)
    list(PREPEND CMAKE_PREFIX_PATH "${_qtiva_host_default}")
    set(QTIVA_HOST_QT_SOURCE "highest found desktop Qt >= ${QT_MIN_VERSION}")
    set(_qtiva_daemon_qt "${_qtiva_host_default}")
else()
    message(FATAL_ERROR
        "No Qt for the daemon: no desktop Qt >= ${QT_MIN_VERSION} among the found "
        "installations. Set QTIVA_HOST_QT_DIR or CMAKE_PREFIX_PATH.")
endif()

# find_package() takes a cached <Package>_DIR as it is and searches no more, so a Qt
# cached by an earlier configure (found through PATH, say) would win over the one
# chosen above. Qt5_DIR / Qt6_DIR of a project that embeds qtiva are its own: they
# are left alone, and qtiva_check_host_qt() tells when they lead to another Qt.
if(_qtiva_daemon_qt)
    file(REAL_PATH "${_qtiva_daemon_qt}" _daemon_real)
    set(_qtiva_cached_qt_vars QtivaDaemonQt_DIR)
    if(PROJECT_IS_TOP_LEVEL)
        list(APPEND _qtiva_cached_qt_vars Qt5_DIR Qt6_DIR)
    endif()
    foreach(_var IN LISTS _qtiva_cached_qt_vars)
        if(${_var})
            get_filename_component(_cached "${${_var}}/../../.." REALPATH)
            if(NOT _cached STREQUAL _daemon_real)
                message(STATUS "qtiva: dropping ${_var}=${${_var}}, not the daemon Qt")
                unset(${_var} CACHE)
            endif()
        endif()
    endforeach()
endif()

# QT_CMAKE_DIR is <Qt>/lib/cmake/Qt<major> as found by find_package().
function(qtiva_check_host_qt QT_CMAKE_DIR QT_VERSION)
    get_filename_component(_used "${QT_CMAKE_DIR}/../../.." REALPATH)
    if(_qtiva_host_qt_dir)
        file(REAL_PATH "${_qtiva_host_qt_dir}" _wanted)
        if(NOT _used STREQUAL _wanted)
            message(FATAL_ERROR
                "The daemon Qt was found at ${_used}, not at QTIVA_HOST_QT_DIR=${_qtiva_host_qt_dir}. "
                "The build directory caches Qt from another configuration; use a fresh build directory.")
        endif()
    endif()
    if(EXISTS "${_used}/mkspecs/qdevice.pri")
        file(STRINGS "${_used}/mkspecs/qdevice.pri" _android_abis REGEX "^DEFAULT_ANDROID_ABIS")
        if(_android_abis)
            message(FATAL_ERROR "The daemon Qt is an Android installation: ${_used}")
        endif()
    endif()
    message(STATUS "qtiva: daemon Qt ${QT_VERSION}: ${_used} (${QTIVA_HOST_QT_SOURCE})")
endfunction()

cmake_minimum_required(VERSION 3.21 FATAL_ERROR)

project(qtiva_test_apps LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
foreach(CFG IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(TOUPPER ${CFG} CFG_UP)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG_UP} "${CMAKE_BINARY_DIR}/bin")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CFG_UP} "${CMAKE_BINARY_DIR}/lib")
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

if(Qt6_FOUND)
    set(QT_VERSION_MAJOR 6)
    message(STATUS "Found Qt 6 (${Qt6_VERSION})")
    find_package(Qt6 REQUIRED CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core Widgets Quick
    )
elseif(Qt5_FOUND)
    set(QT_VERSION_MAJOR 5)
    message(STATUS "Found Qt 5 (${Qt5_VERSION})")
    find_package(Qt5 5.15 REQUIRED CONFIG
        PATHS "${CMAKE_PREFIX_PATH}"
        NO_DEFAULT_PATH
        COMPONENTS Core Widgets Quick
    )

    # For Qt5 Android builds: use QtAndroidCMake from 3rdparty
    if(ANDROID)
        set(QT_ANDROID_CMAKE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/3rdparty/QtAndroidCMake"
            CACHE PATH "Path to QtAndroidCMake directory")
        if(NOT EXISTS "${QT_ANDROID_CMAKE_DIR}/AddQtAndroidApk.cmake")
            message(FATAL_ERROR "QtAndroidCMake not found at: ${QT_ANDROID_CMAKE_DIR}")
        endif()
        include(${QT_ANDROID_CMAKE_DIR}/AddQtAndroidApk.cmake)
    endif()
else()
    message(FATAL_ERROR "Qt not found")
endif()

# Windows desktop test applications must be deployed like normal Windows Qt apps.
if(WIN32 AND NOT ANDROID)
    if(QT_VERSION_MAJOR EQUAL 6)
        set(_QTIVA_QT_CMAKE_DIR "${Qt6_DIR}")
    else()
        set(_QTIVA_QT_CMAKE_DIR "${Qt5_DIR}")
    endif()
    get_filename_component(_QTIVA_QT_PREFIX "${_QTIVA_QT_CMAKE_DIR}/../../.." ABSOLUTE)

    find_program(QTIVA_WINDEPLOYQT_EXECUTABLE
        NAMES windeployqt.exe windeployqt
        HINTS "${_QTIVA_QT_PREFIX}/bin"
        NO_DEFAULT_PATH
    )
    if(NOT QTIVA_WINDEPLOYQT_EXECUTABLE)
        message(FATAL_ERROR "windeployqt not found in Qt installation: ${_QTIVA_QT_PREFIX}/bin")
    endif()

    if(QT_VERSION_MAJOR EQUAL 6)
        find_program(QTIVA_QTPATHS_EXECUTABLE
            NAMES qtpaths6.exe qtpaths.exe qtpaths6 qtpaths
            HINTS "${_QTIVA_QT_PREFIX}/bin"
            NO_DEFAULT_PATH
        )
        if(NOT QTIVA_QTPATHS_EXECUTABLE)
            message(FATAL_ERROR "qtpaths not found in Qt installation: ${_QTIVA_QT_PREFIX}/bin")
        endif()
    endif()
endif()

function(qtiva_deploy_windows_test_app target)
    if(NOT WIN32 OR ANDROID)
        return()
    endif()

    set(oneValueArgs QML_DIR)
    cmake_parse_arguments(QTIVA_DEPLOY "" "${oneValueArgs}" "" ${ARGN})

    set(_QTIVA_WINDEPLOYQT_ARGS
        --force
        --compiler-runtime
        # "$<IF:$<CONFIG:Debug>,--debug,--release>"
    )

    if(QT_VERSION_MAJOR EQUAL 6)
        list(APPEND _QTIVA_WINDEPLOYQT_ARGS
            --qtpaths "${QTIVA_QTPATHS_EXECUTABLE}"
        )
    endif()

    if(QTIVA_DEPLOY_QML_DIR)
        list(APPEND _QTIVA_WINDEPLOYQT_ARGS
            --qmldir "${QTIVA_DEPLOY_QML_DIR}"
        )
    endif()

    list(APPEND _QTIVA_WINDEPLOYQT_ARGS
        "$<TARGET_FILE:${target}>"
    )

    add_custom_target(${target}_windows_deploy ALL
        COMMAND "${CMAKE_COMMAND}" -E env
            "QTDIR=${_QTIVA_QT_PREFIX}"
            "PATH=${_QTIVA_QT_PREFIX}/bin;$ENV{PATH}"
            "${QTIVA_WINDEPLOYQT_EXECUTABLE}" ${_QTIVA_WINDEPLOYQT_ARGS}
        COMMAND "${CMAKE_COMMAND}" -E touch "$<TARGET_FILE_DIR:${target}>/.qtiva_windeployqt_${target}"
        DEPENDS ${target}
        COMMENT "Deploying Qt runtime for ${target} with windeployqt"
        VERBATIM
    )
endfunction()

add_subdirectory(widgets_app)
add_subdirectory(quick_app)
# add_subdirectory(qtwidgets_app)
# add_subdirectory(qtwidgets_full_app)
# add_subdirectory(qtquick_app)
# add_subdirectory(qtquick_full_app)
# # After quick_app: links its qttreeview target on Qt 5
# add_subdirectory(qtquick_itemviews_app)

# # no_qt_app - desktop only (plain C++ executable, no sense on Android)
# if(NOT ANDROID)
#     add_subdirectory(no_qt_app)
# endif()

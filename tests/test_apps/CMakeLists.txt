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

find_package(Qt6 QUIET CONFIG
    PATHS "${CMAKE_PREFIX_PATH}"
    NO_DEFAULT_PATH
    COMPONENTS Core
)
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

add_subdirectory(qtwidgets_app)
add_subdirectory(qtwidgets_full_app)
add_subdirectory(qtquick_app)
add_subdirectory(qtquick_full_app)

# no_qt_app - desktop only (plain C++ executable, no sense on Android)
if(NOT ANDROID)
    add_subdirectory(no_qt_app)
endif()

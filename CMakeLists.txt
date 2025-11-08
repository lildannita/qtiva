cmake_minimum_required(VERSION 3.17 FATAL_ERROR)

project(qtiva)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS False)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(QT_MIN_VERSION 5.15.18)

find_package(
  Qt5 ${QT_MIN_VERSION}
  COMPONENTS Core
             Quick
             Widgets
  REQUIRED)


set(QTIVA_LIB_PREFIX "libqtiva_")
set(QTIVA_BIN_DIR ${CMAKE_BINARY_DIR}/bin)
set(QTIVA_LIB_DIR ${CMAKE_BINARY_DIR}/lib)
set(QTIVA_EXAMPLES_DIR ${CMAKE_BINARY_DIR}/examples)
set(QTIVA_EXAMPLES_BIN_DIR ${QTIVA_EXAMPLES_DIR}/bin)
set(QTIVA_EXAMPLES_LIB_DIR ${QTIVA_EXAMPLES_DIR}/lib)

include_directories(${CMAKE_CURRENT_BINARY_DIR})

add_subdirectory(examples)

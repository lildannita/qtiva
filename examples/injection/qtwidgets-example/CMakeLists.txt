set(example_UI Dialog.ui)
set(example_MOC_HEADERS Dialog.hpp)
set(example_SOURCES
  ${example_MOC_HEADERS}
  main.cpp
  Dialog.cpp)
qt5_wrap_ui(example_SOURCES ${example_UI})
qt5_wrap_cpp(example_SOURCES ${example_MOC_HEADERS})

find_package(Qt5Core REQUIRED)
find_package(Qt5Widgets REQUIRED)

add_executable(injection-qtwidgets-example ${example_SOURCES})
set_target_properties(injection-qtwidgets-example PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${QTIVA_EXAMPLES_BIN_DIR})
target_link_libraries(injection-qtwidgets-example PRIVATE Qt5::Core
                                                          Qt5::Widgets)

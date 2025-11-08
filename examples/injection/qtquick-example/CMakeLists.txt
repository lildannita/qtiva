set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(example_SOURCES main.cpp qml.qrc)
add_executable(injection-qt-quick-example ${example_SOURCES})

find_package(Qt5Core REQUIRED)
find_package(Qt5Qml REQUIRED)
find_package(Qt5Quick REQUIRED)
find_package(Qt5QuickControls2 REQUIRED)

set_target_properties(injection-qt-quick-example PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${QTIVA_EXAMPLES_BIN_DIR})
target_link_libraries(injection-qt-quick-example PRIVATE Qt5::Qml
                                                         Qt5::Core
                                                         Qt5::Quick
                                                         Qt5::QuickControls2)

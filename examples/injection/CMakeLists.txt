add_library(injection_example SHARED hooks.cpp)
set_target_properties(injection_example PROPERTIES PREFIX ${QTIVA_LIB_PREFIX}
                                       OUTPUT_NAME "injection_example"
                                       LIBRARY_OUTPUT_DIRECTORY ${QTIVA_EXAMPLES_LIB_DIR}
                                       RUNTIME_OUTPUT_DIRECTORY ${QTIVA_EXAMPLES_LIB_DIR})
target_link_libraries(injection_example PRIVATE Qt5::CorePrivate)

add_subdirectory(qtquick-example)
add_subdirectory(qtwidgets-example)

find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Test)

set(SOURCES
    main.cpp
    MainWindow.hpp
    MainWindow.cpp
    EventLog.hpp
    EventLog.cpp
    areas/AreaUtils.hpp
    areas/ButtonsArea.hpp
    areas/ButtonsArea.cpp
    areas/TextArea.hpp
    areas/TextArea.cpp
    drivers/Drivers.hpp
    drivers/Drivers.cpp
    drivers/ButtonsDriver.cpp
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(widgets_app ${SOURCES})
elseif(ANDROID)
    add_library(widgets_app SHARED ${SOURCES})
    add_qt_android_apk(widgets_app_apk widgets_app
        NAME "widgets_app"
        PACKAGE_NAME "com.qtiva.test.widgets_app"
        PACKAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../platforms/android"
        APK_BUILD_TYPE "${APK_BUILD_TYPE}"
    )
else()
    add_executable(widgets_app ${SOURCES})
endif()

target_include_directories(widgets_app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(widgets_app PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Test
)

qtiva_deploy_windows_test_app(widgets_app)

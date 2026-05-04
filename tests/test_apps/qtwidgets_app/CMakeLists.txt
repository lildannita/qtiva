find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets)

set(SOURCES main.cpp)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(qtwidgets_app ${SOURCES})
elseif(ANDROID)
    add_library(qtwidgets_app SHARED ${SOURCES})
    add_qt_android_apk(qtwidgets_app_apk qtwidgets_app
        NAME "qtwidgets_app"
        PACKAGE_NAME "com.qtiva.test.qtwidgets_app"
        PACKAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../platforms/android"
        APK_BUILD_TYPE "${APK_BUILD_TYPE}"
    )
else()
    add_executable(qtwidgets_app ${SOURCES})
endif()

target_link_libraries(qtwidgets_app PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
)

qtiva_deploy_windows_test_app(qtwidgets_app)

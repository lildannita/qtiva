find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets)

set(SOURCES
    main.cpp
    mainwindow.h
    mainwindow.cpp
    dialog.h
    customDelegate.h
    mainwindow.ui
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(qtwidgets_full_app ${SOURCES})
elseif(ANDROID)
    add_library(qtwidgets_full_app SHARED ${SOURCES})
    add_qt_android_apk(qtwidgets_full_app_apk qtwidgets_full_app
        NAME "qtwidgets_full_app"
        PACKAGE_NAME "com.qtiva.test.qtwidgets_full_app"
        PACKAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../platforms/android"
        APK_BUILD_TYPE "${APK_BUILD_TYPE}"
    )
else()
    add_executable(qtwidgets_full_app ${SOURCES})
endif()

target_link_libraries(qtwidgets_full_app PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
)

qtiva_deploy_windows_test_app(qtwidgets_full_app)

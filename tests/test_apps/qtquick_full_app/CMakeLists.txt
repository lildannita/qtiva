find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Quick)

set(SOURCES main.cpp qml.qrc)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(qtquick_full_app ${SOURCES})
elseif(ANDROID)
    add_library(qtquick_full_app SHARED ${SOURCES})
    add_qt_android_apk(qtquick_full_app_apk qtquick_full_app
        NAME "qtquick_full_app"
        PACKAGE_NAME "com.qtiva.test.qtquick_full_app"
        PACKAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../platforms/android"
        APK_BUILD_TYPE "${APK_BUILD_TYPE}"
    )
else()
    add_executable(qtquick_full_app ${SOURCES})
endif()

target_link_libraries(qtquick_full_app PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Quick
)

qtiva_deploy_windows_test_app(qtquick_full_app
    QML_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
)

find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Quick)

set(SOURCES main.cpp qml.qrc)
if(QT_VERSION_MAJOR EQUAL 6)
    # Qt Quick has its own TreeView since Qt 6.3
    list(APPEND SOURCES qml_qt6.qrc)
else()
    list(APPEND SOURCES qml_qt5.qrc)
endif()

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(qtquick_itemviews_app ${SOURCES})
elseif(ANDROID)
    add_library(qtquick_itemviews_app SHARED ${SOURCES})
    add_qt_android_apk(qtquick_itemviews_app_apk qtquick_itemviews_app
        NAME "qtquick_itemviews_app"
        PACKAGE_NAME "com.qtiva.test.qtquick_itemviews_app"
        PACKAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../platforms/android"
        APK_BUILD_TYPE "${APK_BUILD_TYPE}"
    )
else()
    add_executable(qtquick_itemviews_app ${SOURCES})
endif()

target_link_libraries(qtquick_itemviews_app PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Quick
)

if(QT_VERSION_MAJOR EQUAL 5)
    # The qttreeview target is defined in quick_app
    target_link_libraries(qtquick_itemviews_app PRIVATE qttreeview)
endif()

qtiva_deploy_windows_test_app(qtquick_itemviews_app
    QML_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
)

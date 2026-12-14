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
    # The Qt 5 TreeView from qt-extensions. Its own build is qmake only (a QML
    # plugin installed into Qt), so its sources are built into the app and
    # main.cpp registers the types the plugin would.
    set(QTTREEVIEW_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/qttreeview/src")
    if(NOT EXISTS "${QTTREEVIEW_SRC_DIR}/qquicktreeview.cpp")
        message(FATAL_ERROR "qttreeview not found at ${QTTREEVIEW_SRC_DIR}: "
                            "run 'git submodule update --init tests/3rdparty/qttreeview'")
    endif()
    if(NOT TARGET Qt5::QuickPrivate)
        message(FATAL_ERROR "qttreeview needs the private headers of Qt Quick")
    endif()

    add_library(qttreeview STATIC
        "${QTTREEVIEW_SRC_DIR}/qquicktreeview_p.h"
        "${QTTREEVIEW_SRC_DIR}/qquicktreeview_p_p.h"
        "${QTTREEVIEW_SRC_DIR}/qquicktreeview.cpp"
        "${QTTREEVIEW_SRC_DIR}/qquicktreemodeladaptor_p.h"
        "${QTTREEVIEW_SRC_DIR}/qquicktreemodeladaptor.cpp"
    )
    set_target_properties(qttreeview PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(qttreeview PUBLIC "${QTTREEVIEW_SRC_DIR}")
    target_link_libraries(qttreeview PUBLIC Qt5::Quick Qt5::QuickPrivate)

    target_link_libraries(qtquick_itemviews_app PRIVATE qttreeview)
endif()

qtiva_deploy_windows_test_app(qtquick_itemviews_app
    QML_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
)

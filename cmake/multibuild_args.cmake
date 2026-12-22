# Android SDK / NDK / Java are intentionally resolved only when Android builds
# are explicitly enabled. This keeps desktop-only Windows/Linux/macOS builds
# independent from any Android environment variables present on the machine.
set(_DEFAULT_ANDROID_SDK "")
set(_DEFAULT_ANDROID_NDK "")
set(_DEFAULT_JAVA_HOME "")

if(QTIVA_BUILD_ANDROID_AGENTS)
    # Android SDK
    if(NOT QTIVA_ANDROID_SDK)
        if(DEFINED ENV{ANDROID_HOME})
            set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_HOME}")
        elseif(DEFINED ENV{ANDROID_SDK})
            set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_SDK}")
        elseif(DEFINED ENV{ANDROID_SDK_ROOT})
            set(_DEFAULT_ANDROID_SDK "$ENV{ANDROID_SDK_ROOT}")
        endif()
    else()
        set(_DEFAULT_ANDROID_SDK "${QTIVA_ANDROID_SDK}")
    endif()

    # Android NDK
    if(NOT QTIVA_ANDROID_NDK)
        if(DEFINED ENV{ANDROID_NDK})
            set(_DEFAULT_ANDROID_NDK "$ENV{ANDROID_NDK}")
        endif()
    else()
        set(_DEFAULT_ANDROID_NDK "${QTIVA_ANDROID_NDK}")
    endif()

    # Java
    if(NOT QTIVA_JAVA_HOME)
        if(DEFINED ENV{JAVA_HOME})
            set(_DEFAULT_JAVA_HOME "$ENV{JAVA_HOME}")
        endif()
    else()
        set(_DEFAULT_JAVA_HOME "${QTIVA_JAVA_HOME}")
    endif()
endif()

set(QTIVA_ANDROID_SDK "${_DEFAULT_ANDROID_SDK}" CACHE PATH "Android SDK path")
set(QTIVA_ANDROID_NDK "${_DEFAULT_ANDROID_NDK}" CACHE PATH "Android NDK path")
set(QTIVA_JAVA_HOME "${_DEFAULT_JAVA_HOME}" CACHE PATH "Java home path")

unset(_DEFAULT_ANDROID_SDK)
unset(_DEFAULT_ANDROID_NDK)
unset(_DEFAULT_JAVA_HOME)

set(QTIVA_MULTIBUILD_ARGS "")
list(APPEND QTIVA_MULTIBUILD_ARGS "--qt-installs-file" "${QTIVA_QT_INSTALLS_FILE}")
list(APPEND QTIVA_MULTIBUILD_ARGS "--android-api-level" "${QTIVA_ANDROID_API_LEVEL}")
list(APPEND QTIVA_MULTIBUILD_ARGS "--force")
list(APPEND QTIVA_MULTIBUILD_ARGS "--quiet")

if(NOT QTIVA_BUILD_DESKTOP_AGENTS)
    list(APPEND QTIVA_MULTIBUILD_ARGS "--skip-desktop")
endif()

if(QTIVA_BUILD_ANDROID_AGENTS)
    if(QTIVA_ANDROID_SDK)
        list(APPEND QTIVA_MULTIBUILD_ARGS "--android-sdk" "${QTIVA_ANDROID_SDK}")
    endif()
    if(QTIVA_ANDROID_NDK)
        list(APPEND QTIVA_MULTIBUILD_ARGS "--android-ndk" "${QTIVA_ANDROID_NDK}")
    endif()
    if(QTIVA_JAVA_HOME)
        list(APPEND QTIVA_MULTIBUILD_ARGS "--java-home" "${QTIVA_JAVA_HOME}")
    endif()
else()
    list(APPEND QTIVA_MULTIBUILD_ARGS "--skip-android")
endif()

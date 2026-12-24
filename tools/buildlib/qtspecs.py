from __future__ import annotations

from pathlib import Path
from typing import Dict, Final, Tuple

from buildlib.constants import ANDROID_ABIS
from buildlib.log import die
from buildlib.qtbuild import (
    QtSource, QtBuild, QT_PATCHES_DIR,
    QT515_SUPER_SHA, QT65_SUPER_SHA, QT68_SUPER_SHA,
    QT515_LABEL, QT65_LABEL, QT68_LABEL,
    WT_QT515_NAME, WT_QT65_NAME, WT_QT68_NAME,
    PLATFORM_LINUX, PLATFORM_MACOS, PLATFORM_ANDROID, PLATFORM_WINDOWS,
)


# --- Sources ------------------------------------------------------------------
QT515: Final[QtSource] = QtSource(QT515_LABEL, QT515_SUPER_SHA, WT_QT515_NAME)
QT65: Final[QtSource] = QtSource(QT65_LABEL, QT65_SUPER_SHA, WT_QT65_NAME)
QT68: Final[QtSource] = QtSource(QT68_LABEL, QT68_SUPER_SHA, WT_QT68_NAME)

# --- Module lists -------------------------------------------------------------
# Only modules with a consumer in qtiva (agent, daemon, test apps) or planned
# for one (translations, virtual keyboard). Everything else declared in the
# supermodule's .gitmodules is passed to configure as `-skip`.
QT5_MODULES: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qtgraphicaleffects",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qttranslations",
    "qtquickcontrols",
    "qtquickcontrols2",
)
QT6_MODULES: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qttranslations",
    "qtshadertools",
)
LINUX_EXTRA_MODULES: Final[Tuple[str, ...]] = ("qtwayland",)
QT5_ANDROID_EXTRA_MODULES: Final[Tuple[str, ...]] = ("qtandroidextras",)

# --- Configure args -----------------------------------------------------------
QT_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-use-gold-linker",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    # A newer system md4c changes its dialect flags and breaks Qt's static_assert
    "-qt-libmd4c",
    # "-no-feature-textodfwriter",
    # "-no-feature-textmarkdownwriter",
    # "-no-feature-pdf",
    # "-no-feature-movie",
    # "-no-feature-printer",
    # "-no-feature-cups",
)
QT_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    "-sysconfdir", "/etc/xdg",
)
QT_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    "-no-feature-securetransport",
    "-device-option", "QMAKE_APPLE_DEVICE_ARCHS=arm64",
)
QT_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    "--disable-rpath",
    "-no-dbus",
)

# Qt 5.15
QT5_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    # "-v",
    *QT_CONFIGURE_BASE_ARGS,
    "-no-feature-ftp",
    "-recheck-all",
)
QT5_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_LINUX_ARGS,
)
QT5_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_MACOS_ARGS,
)
QT5_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_ANDROID_ARGS,
    "-xplatform", "android-clang",
    "-no-qml-debug",
)

# Qt 6.x
QT6_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    *QT_CONFIGURE_BASE_ARGS,
    "-no-feature-clangcpp",
    "-no-feature-clang",
)
QT6_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_LINUX_ARGS,
)
QT6_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_MACOS_ARGS,
)
QT6_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_ANDROID_ARGS,
    "-no-feature-qml-debug",
)

# Windows (explicit per toolchain / Qt version)
QT5_CONFIGURE_WINDOWS_MINGW_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-platform", "win32-g++",
    "-opengl", "desktop",
    "-no-feature-d3d12",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-ftp",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-qt-libmd4c",
    "-recheck-all",
)
QT5_CONFIGURE_WINDOWS_MSVC_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-platform", "win32-msvc",
    "-opengl", "desktop",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-ftp",
    "-no-feature-schannel",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-qt-libmd4c",
    "-recheck-all",
)
QT6_CONFIGURE_WINDOWS_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-schannel",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-qt-libmd4c",
    "-no-feature-clangcpp",
    "-no-feature-clang",
)

# --- Patches ------------------------------------------------------------------
# Layout: qt-patches/Qt-<major.minor>/<Unix|Windows|Android>/<module>/*.patch.
# Everything found there is applied automatically; a patch for a module that is
# not in the build's module list is an error.
PATCH_PLATFORM_DIRS: Final[Dict[str, str]] = {
    PLATFORM_LINUX: "Unix",
    PLATFORM_MACOS: "Unix",
    PLATFORM_ANDROID: "Android",
    PLATFORM_WINDOWS: "Windows",
}


def patch_dir(source: QtSource, platform: str) -> Path:
    major_minor = ".".join(source.version.split(".")[:2])
    return QT_PATCHES_DIR / f"Qt-{major_minor}" / PATCH_PLATFORM_DIRS[platform]


# =============================================================================
# Builds
# =============================================================================

def _desktop_platform_check(platform: str) -> None:
    if platform not in (PLATFORM_LINUX, PLATFORM_MACOS):
        die(f"Not a Unix desktop platform: {platform}")


def qt5_desktop(platform: str) -> QtBuild:
    _desktop_platform_check(platform)
    linux = platform == PLATFORM_LINUX
    return QtBuild(
        source=QT515,
        platform=platform,
        modules=(*QT5_MODULES, *(LINUX_EXTRA_MODULES if linux else ())),
        configure_args=QT5_CONFIGURE_LINUX_ARGS if linux else QT5_CONFIGURE_MACOS_ARGS,
        patch_dirs=(patch_dir(QT515, platform),),
    )


def qt5_android() -> QtBuild:
    return QtBuild(
        source=QT515,
        platform=PLATFORM_ANDROID,
        modules=(*QT5_MODULES, *QT5_ANDROID_EXTRA_MODULES),
        configure_args=QT5_CONFIGURE_ANDROID_ARGS,
        patch_dirs=(patch_dir(QT515, PLATFORM_ANDROID),),
        android_abis=ANDROID_ABIS,
    )


def qt6_desktop(source: QtSource, platform: str) -> QtBuild:
    _desktop_platform_check(platform)
    linux = platform == PLATFORM_LINUX
    return QtBuild(
        source=source,
        platform=platform,
        modules=(*QT6_MODULES, *(LINUX_EXTRA_MODULES if linux else ())),
        configure_args=QT6_CONFIGURE_LINUX_ARGS if linux else QT6_CONFIGURE_MACOS_ARGS,
        patch_dirs=(patch_dir(source, platform),),
    )


def qt6_android(source: QtSource) -> QtBuild:
    return QtBuild(
        source=source,
        platform=PLATFORM_ANDROID,
        modules=QT6_MODULES,
        configure_args=QT6_CONFIGURE_ANDROID_ARGS,
        patch_dirs=(patch_dir(source, PLATFORM_ANDROID),),
        android_abis=ANDROID_ABIS,
    )


def qt5_windows(toolchain: str) -> QtBuild:
    if toolchain == "mingw":
        configure_args = QT5_CONFIGURE_WINDOWS_MINGW_ARGS
    elif toolchain == "msvc":
        configure_args = QT5_CONFIGURE_WINDOWS_MSVC_ARGS
    else:
        die(f"Unknown Windows toolchain: {toolchain}")
        configure_args = ()  # unreachable
    return QtBuild(
        source=QT515,
        platform=PLATFORM_WINDOWS,
        modules=QT5_MODULES,
        configure_args=configure_args,
        patch_dirs=(patch_dir(QT515, PLATFORM_WINDOWS),),
    )


def qt6_windows(source: QtSource) -> QtBuild:
    return QtBuild(
        source=source,
        platform=PLATFORM_WINDOWS,
        modules=QT6_MODULES,
        configure_args=QT6_CONFIGURE_WINDOWS_ARGS,
        patch_dirs=(patch_dir(source, PLATFORM_WINDOWS),),
    )


def worktree_modules(*builds: QtBuild) -> Tuple[str, ...]:
    """Union of the module lists of all builds sharing one worktree."""
    modules: list[str] = []
    for build in builds:
        for module in build.modules:
            if module not in modules:
                modules.append(module)
    return tuple(modules)

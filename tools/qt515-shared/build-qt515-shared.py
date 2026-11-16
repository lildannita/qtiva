#!/usr/bin/env python3
# -*- coding: utf-8 -*-

from __future__ import annotations

import argparse
import dataclasses
import sys
from pathlib import Path
from typing import Final, Optional, Tuple

# Make `buildlib` importable (tools/ is the parent of this directory).
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from buildlib.log import set_tag, log, die
from buildlib.platform import is_linux, is_macos, which
from buildlib.process import set_dry_run
from buildlib.qtbuild import (
    QtBuild, AndroidToolchain,
    BUILD_QT_PREFIX_DIRNAME, BUILD_QT_ANDROID_SUFFIX_DIRNAME,
    INSTALL_QT_PREFIX_DIRNAME, INSTALL_QT_ANDROID_SUFFIX_DIRNAME,
    PLATFORM_LINUX, PLATFORM_MACOS,
    ensure_super_repo, ensure_worktree, run_init_repository, reset_all_submodules,
    build_qt,
)
from buildlib.qtspecs import (
    QT515,
    qt5_desktop, qt5_android, worktree_modules,
)
from buildlib.android import (
    resolve_android_sdk,
    resolve_android_ndk,
    make_android_env,
    log_android_env,
)
from buildlib.java import JAVA_VERSION_QT5, find_java_home

set_tag("qt515-shared")

# --- Additions on top of the base Qt 5.15 build -------------------------------
SHARED_PATCHES_DIR: Final[Path] = Path(__file__).resolve().parent / "patches"
SHARED_INSTALL_ROOT_DIRNAME: Final[str] = "shared"
SHARED_BUILD_SUFFIX: Final[str] = "-shared"

SHARED_MODULES: Final[Tuple[str, ...]] = ("qtconnectivity",)

SHARED_CONFIGURE_ARGS: Final[Tuple[str, ...]] = (
    "-no-feature-textodfwriter",
    "-no-feature-textmarkdownwriter",
    "-no-system-proxies",
    "-no-feature-networkproxy",
    "-no-feature-socks5",
    "-no-feature-gssapi",
    "-no-feature-qml-xml-http-request",
    "-no-feature-qml-network",
    "-no-feature-assistant",
    "-no-feature-qdoc",
    "-no-feature-qdbus",
)
SHARED_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    "-no-dbus",
)

# Same layout as qt-patches/Qt-5.15/: <Platform>/<module>/*.patch
SHARED_ANDROID_PATCH_DIR: Final[Path] = SHARED_PATCHES_DIR / "Android"

SHARED_COPY_SOURCES: Final[Tuple[str, ...]] = ("qtbase/src/3rdparty/freetype",)

REQUIRED_TOOLS: Final[Tuple[str, ...]] = ("git", "perl", "cmake", "make")


# =============================================================================
# Build descriptions
# =============================================================================

def shared_desktop(platform: str) -> QtBuild:
    base = qt5_desktop(platform)
    macos_args = SHARED_CONFIGURE_MACOS_ARGS if platform == PLATFORM_MACOS else ()
    return dataclasses.replace(
        base,
        modules=(*base.modules, *SHARED_MODULES),
        configure_args=(*base.configure_args, *SHARED_CONFIGURE_ARGS, *macos_args),
        copy_sources=SHARED_COPY_SOURCES,
    )


def shared_android(abis: Tuple[str, ...]) -> QtBuild:
    base = qt5_android()
    return dataclasses.replace(
        base,
        modules=(*base.modules, *SHARED_MODULES),
        configure_args=(*base.configure_args, *SHARED_CONFIGURE_ARGS),
        patch_dirs=(*base.patch_dirs, SHARED_ANDROID_PATCH_DIR),
        android_abis=abis,
        copy_sources=SHARED_COPY_SOURCES,
    )


def host_platform() -> str:
    if is_linux():
        return PLATFORM_LINUX
    if is_macos():
        return PLATFORM_MACOS
    die("The shared Qt 5.15 build supports Linux and macOS hosts only.")
    return ""  # unreachable


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(
        prog="build-qt515-shared.py",
        description="Build Qt 5.15 (desktop [Linux/macOS] + Android) with extra modules and options.",
    )
    parser.add_argument("repo_path", type=Path, help="Full path to Qt supermodule repository (https://invent.kde.org/qt/qt/qt5).")

    # Build selection
    parser.add_argument("--skip-desktop", action="store_true", help="Skip the desktop build.")
    parser.add_argument("--skip-android", action="store_true", help="Skip the Android build.")
    parser.add_argument("--android-abis", default=",".join(qt5_android().android_abis),
                        help="Comma-separated Android ABIs for the single multi-ABI build (default: %(default)s).")

    # Install layout
    parser.add_argument("--install-root", type=Path, default=None,
                        help=f"Root for the default install prefixes "
                             f"{INSTALL_QT_PREFIX_DIRNAME}{QT515.version}[{INSTALL_QT_ANDROID_SUFFIX_DIRNAME}] "
                             f"(default: <repo_path>/../{SHARED_INSTALL_ROOT_DIRNAME}).")
    parser.add_argument("--desktop-prefix", type=Path, default=None,
                        help="Final install prefix of the desktop build (overrides --install-root).")
    parser.add_argument("--android-prefix", type=Path, default=None,
                        help="Final install prefix of the Android build (overrides --install-root).")
    parser.add_argument("--staging-root", type=Path, default=None,
                        help="If set, files are installed to <staging-root>/<prefix name> (Qt -extprefix) "
                             "while the prefix paths compiled into Qt stay as given; copy them to the "
                             "prefix afterwards.")

    # Android paths
    parser.add_argument("--android-sdk", type=Path, default=None, help="Android SDK path (or env ANDROID_HOME [or ANDROID_SDK/ANDROID_SDK_ROOT]).")
    parser.add_argument("--android-ndk", type=Path, default=None, help="Android NDK path (or env ANDROID_NDK).")
    parser.add_argument("--java-home-11", type=Path, default=None, dest="java_home_11",
                        help="JAVA_HOME for OpenJDK 11 (used for Qt 5.15).")

    # Cleanup
    parser.add_argument("--clean-build-dirs", action="store_true",
                        help="Remove build directories after successful installation.")
    parser.add_argument("--dry-run", action="store_true",
                        help="Print git/configure/build commands without running them "
                             "(needs an existing, initialised worktree).")

    args = parser.parse_args()

    set_dry_run(args.dry_run)
    platform = host_platform()

    for tool in REQUIRED_TOOLS:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    java_home: Optional[Path] = None
    if not args.skip_android:
        android_sdk = resolve_android_sdk(args.android_sdk)
        android_ndk = resolve_android_ndk(args.android_ndk)
        java_home = find_java_home(JAVA_VERSION_QT5, args.java_home_11)

    repo_path = args.repo_path.resolve()
    ensure_super_repo(repo_path)
    sibling_root = repo_path.parent

    install_root = (args.install_root or sibling_root / SHARED_INSTALL_ROOT_DIRNAME).resolve()
    desktop_prefix = (args.desktop_prefix or install_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT515.version}").resolve()
    android_prefix = (args.android_prefix or Path(f"{install_root / INSTALL_QT_PREFIX_DIRNAME}{QT515.version}{INSTALL_QT_ANDROID_SUFFIX_DIRNAME}")).resolve()
    staging_root: Optional[Path] = args.staging_root.resolve() if args.staging_root else None

    worktree = sibling_root / QT515.worktree
    build_root = worktree / f"{BUILD_QT_PREFIX_DIRNAME}{QT515.version}{SHARED_BUILD_SUFFIX}"
    build_android_root = Path(str(build_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)

    desktop = None if args.skip_desktop else shared_desktop(platform)
    android = None if args.skip_android else shared_android(tuple(a for a in args.android_abis.split(",") if a))
    if desktop is None and android is None:
        die("Nothing to build: both --skip-desktop and --skip-android given.")

    # Worktree shared with build-qt.py: same commit, module list extended
    # by qtconnectivity (build-qt.py skips it through the computed -skip list).
    ensure_worktree(repo_path, worktree, QT515.super_sha)
    reset_all_submodules(worktree)
    log(f"Initializing Qt {QT515.version} submodules (shared)")
    run_init_repository(worktree, worktree_modules(*(b for b in (desktop, android) if b)))

    if desktop is not None:
        build_qt(
            desktop,
            src=worktree,
            build_dir=build_root,
            prefix=desktop_prefix,
            extprefix=staging_root / desktop_prefix.name if staging_root else None,
            clean_build_dir=args.clean_build_dirs,
        )

    if android is not None:
        env = make_android_env(android_sdk, android_ndk, java_home)  # type: ignore[arg-type]
        log_android_env(env, android_prefix.name)
        build_qt(
            android,
            src=worktree,
            build_dir=build_android_root,
            prefix=android_prefix,
            extprefix=staging_root / android_prefix.name if staging_root else None,
            env=env,
            android=AndroidToolchain(sdk=android_sdk, ndk=android_ndk),  # type: ignore[arg-type]
            clean_build_dir=args.clean_build_dirs,
        )

    log("Done.")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Build Qt 5.15 / 6.5 / 6.8 from the KDE supermodule.

Linux / macOS: desktop + Android (Qt 6 Android needs the desktop build of the
same version as host). Windows: desktop only, MinGW or MSVC (prerequisites in
buildlib/winenv.py).

What gets built is described in buildlib/qtspecs.py; this script only resolves
the environment and drives buildlib.qtbuild.build_qt.

Layout (next to the supermodule clone <repo_path>):
    Linux / macOS:  <root>/qt-<major.minor>/            worktrees (build dirs inside)
                    <root>/Qt-<version>[-Android[-<abi>]] installs
    Windows:        <root>/<MinGW|MSVC>/...               same, per toolchain
"""

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.log import set_tag, log, warn, die
from buildlib.platform import is_linux, is_macos, is_windows, which, find_windows_make
from buildlib.process import set_dry_run
from buildlib.qtbuild import (
    QtSource, QtBuild, AndroidToolchain,
    BUILD_QT_PREFIX_DIRNAME, BUILD_QT_ANDROID_SUFFIX_DIRNAME,
    INSTALL_QT_PREFIX_DIRNAME, INSTALL_QT_ANDROID_SUFFIX_DIRNAME,
    PLATFORM_LINUX, PLATFORM_MACOS,
    ensure_super_repo, ensure_worktree, run_init_repository, reset_all_submodules,
    build_qt,
)
from buildlib.qtspecs import (
    QT515, QT65, QT68,
    qt5_desktop, qt5_android, qt6_desktop, qt6_android, qt5_windows, qt6_windows,
    worktree_modules,
)

set_tag("qtbuild")

# --- Required tools (Unix; Windows lists live in buildlib/winenv.py) ---------
REQUIRED_TOOLS_UNIX: Tuple[str, ...] = ("git", "perl", "cmake", "ninja")


# =============================================================================
# Common helpers
# =============================================================================

def looks_like_qt6_installed(prefix: Path) -> bool:
    return (prefix / "bin" / "qtpaths").exists() or (prefix / "bin" / "qtpaths6").exists()


def selected_sources(args: argparse.Namespace) -> List[QtSource]:
    sources: List[QtSource] = []
    if not args.skip_qt515:
        sources.append(QT515)
    if not args.skip_qt65:
        sources.append(QT65)
    if not args.skip_qt68:
        sources.append(QT68)
    return sources


def prepare_worktree(repo_path: Path, worktree: Path, source: QtSource, modules: Tuple[str, ...]) -> None:
    ensure_worktree(repo_path, worktree, source.super_sha)
    reset_all_submodules(worktree)
    log(f"Initializing Qt {source.version} submodules")
    run_init_repository(worktree, modules)


# =============================================================================
# Linux / macOS
# =============================================================================

def build_version_unix(
    source: QtSource,
    desktop: Optional[QtBuild],
    android: Optional[QtBuild],
    sibling_root: Path,
    android_sdk: Optional[Path],
    android_ndk: Optional[Path],
    java_home: Optional[Path],
    clean_build_dirs: bool,
) -> None:
    from buildlib.android import make_android_env, log_android_env

    worktree = sibling_root / source.worktree
    install_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{source.version}"
    install_android_root = Path(str(install_root) + INSTALL_QT_ANDROID_SUFFIX_DIRNAME)
    build_root = worktree / f"{BUILD_QT_PREFIX_DIRNAME}{source.version}"
    build_android_root = Path(str(build_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)

    if desktop is not None:
        build_qt(
            desktop,
            src=worktree,
            build_dir=build_root,
            prefix=install_root,
            clean_build_dir=clean_build_dirs,
        )

    if android is not None:
        # Build order: Qt6 Android requires the Qt6 desktop host of the same version.
        host_prefix: Optional[Path] = None
        if source.major == 6:
            if not looks_like_qt6_installed(install_root):
                die(f"Qt {source.version} android build requires Qt {source.version} desktop host.")
            host_prefix = install_root

        env = make_android_env(android_sdk, android_ndk, java_home)  # type: ignore[arg-type]
        log_android_env(env, install_android_root.name)
        build_qt(
            android,
            src=worktree,
            build_dir=build_android_root,
            prefix=install_android_root,
            env=env,
            android=AndroidToolchain(sdk=android_sdk, ndk=android_ndk),  # type: ignore[arg-type]
            host_prefix=host_prefix,
            clean_build_dir=clean_build_dirs,
        )


def main_unix(args: argparse.Namespace, repo_path: Path) -> None:
    from buildlib.xcode import (
        XCODE_FULL_DEVELOPER_DIR,
        xcode_get_current_developer_dir,
        xcode_is_full_xcode,
        xcode_full_xcode_exists,
        xcode_switch_to,
        xcode_restore,
    )
    from buildlib.android import resolve_android_sdk, resolve_android_ndk
    from buildlib.java import JAVA_VERSION_QT5, JAVA_VERSION_QT6, find_java_home

    platform = PLATFORM_LINUX if is_linux() else PLATFORM_MACOS

    for tool in REQUIRED_TOOLS_UNIX:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

    # macOS: save original Xcode developer directory so we can restore it later
    original_xcode_dir: Optional[str] = xcode_get_current_developer_dir()
    xcode_switched = False

    if is_macos() and not args.dry_run:
        if original_xcode_dir is not None:
            log(f"Current Xcode developer directory: {original_xcode_dir}")

        # Try to switch to full Xcode right away (preferred for ALL Qt versions).
        if not xcode_is_full_xcode(original_xcode_dir):
            if xcode_full_xcode_exists():
                xcode_switch_to(XCODE_FULL_DEVELOPER_DIR)
                xcode_switched = True
                log("Switched to full Xcode (preferred for all Qt builds).")
            else:
                # Full Xcode is not installed.
                # Qt 5.15 and 6.5 can still build with CLT - just warn.
                # Qt 6.8 absolutely requires full Xcode - die.
                if not args.skip_qt68:
                    die(
                        "Qt 6.8 requires full Xcode, but /Applications/Xcode.app was not found.\n"
                        "Alternatively, pass --skip-qt68 to skip the Qt 6.8 build."
                    )
                warn(
                    "Full Xcode is not installed - using Command Line Tools.\n"
                    "  This is acceptable for Qt 5.15 and 6.5, but Qt 6.8 would require full Xcode."
                )

    # Android SDK/NDK (resolve early so we fail fast)
    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    if not args.skip_android:
        android_sdk = resolve_android_sdk(args.android_sdk)
        android_ndk = resolve_android_ndk(args.android_ndk)

    # Java (resolve early so we fail fast)
    need_java11 = not args.skip_qt515 and not args.skip_android
    need_java17 = not args.skip_android and not (args.skip_qt65 and args.skip_qt68)
    java11_home: Optional[Path] = find_java_home(JAVA_VERSION_QT5, args.java_home_11) if need_java11 else None
    java17_home: Optional[Path] = find_java_home(JAVA_VERSION_QT6, args.java_home_17) if need_java17 else None

    ensure_super_repo(repo_path)
    sibling_root = repo_path.parent  # {repo_path}/..

    # Selected builds per version: (source, desktop build, android build, java home)
    selected: List[Tuple[QtSource, Optional[QtBuild], Optional[QtBuild], Optional[Path]]] = []
    for source in selected_sources(args):
        if source.major == 5:
            desktop = qt5_desktop(platform)
            android = qt5_android()
            java_home = java11_home
        else:
            desktop = qt6_desktop(source, platform)
            android = qt6_android(source)
            java_home = java17_home
        selected.append((
            source,
            None if args.skip_desktop else desktop,
            None if args.skip_android else android,
            java_home,
        ))

    for source, desktop, android, _ in selected:
        prepare_worktree(
            repo_path, sibling_root / source.worktree, source,
            worktree_modules(*(b for b in (desktop, android) if b)),
        )

    try:
        for source, desktop, android, java_home in selected:
            build_version_unix(
                source=source,
                desktop=desktop,
                android=android,
                sibling_root=sibling_root,
                android_sdk=android_sdk,
                android_ndk=android_ndk,
                java_home=java_home,
                clean_build_dirs=args.clean_build_dirs,
            )
        log("Done.")
    finally:
        # macOS: restore original Xcode developer directory if we switched it
        if xcode_switched:
            xcode_restore(original_xcode_dir)


# =============================================================================
# Windows
# =============================================================================

def main_windows(args: argparse.Namespace, repo_path: Path) -> None:
    from buildlib.winenv import (
        REQUIRED_TOOLS_MINGW, REQUIRED_TOOLS_MSVC,
        prepare_msvc_env, prepare_mingw_env, verify_tools_in_env, toolchain_root_dirname,
    )

    toolchain: str = args.toolchain
    if not toolchain:
        die("--toolchain {mingw,msvc} is required on Windows.")

    msys2_root = args.msys2_path or Path(r"C:\msys64")
    msys2_mingw_bin = msys2_root / "mingw64" / "bin"

    log(f"Toolchain: {toolchain}")
    log(f"MSYS2 MinGW bin: {msys2_mingw_bin}")

    env: Dict[str, str]
    if toolchain == "msvc":
        env = prepare_msvc_env(msys2_mingw_bin)
        required_tools = REQUIRED_TOOLS_MSVC
    else:
        env = prepare_mingw_env(msys2_mingw_bin)
        required_tools = REQUIRED_TOOLS_MINGW

    log("Verifying tools:")
    verify_tools_in_env(env, required_tools)
    os.environ.update(env)

    ensure_super_repo(repo_path)

    # MinGW and MSVC builds live in separate sibling directories so that the
    # install / build directory names stay toolchain-neutral.
    toolchain_root = repo_path.parent / toolchain_root_dirname(toolchain)
    toolchain_root.mkdir(parents=True, exist_ok=True)
    log(f"Toolchain root: {toolchain_root}")

    selected: List[QtBuild] = [
        qt5_windows(toolchain) if source.major == 5 else qt6_windows(source)
        for source in selected_sources(args)
    ]

    for build in selected:
        prepare_worktree(repo_path, toolchain_root / build.source.worktree, build.source, build.modules)

    for build in selected:
        source = build.source
        worktree = toolchain_root / source.worktree
        # Qt 6 builds with cmake --build; make_cmd is only consulted for Qt 5.
        make_cmd = find_windows_make(toolchain) if source.major == 5 else None
        build_qt(
            build,
            src=worktree,
            build_dir=worktree / f"{BUILD_QT_PREFIX_DIRNAME}{source.version}",
            prefix=toolchain_root / f"{INSTALL_QT_PREFIX_DIRNAME}{source.version}",
            env=env,
            make_cmd=make_cmd,
            clean_build_dir=args.clean_build_dirs,
        )

    log("Done.")


# =============================================================================
# Main
# =============================================================================

def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="build-qt.py",
        description="Build Qt 5.15/6.5/6.8 from the KDE supermodule "
                    "(Linux/macOS: desktop + Android; Windows: desktop, MinGW or MSVC).",
    )
    parser.add_argument("repo_path", type=Path,
                        help="Full path to the Qt supermodule repository (https://invent.kde.org/qt/qt/qt5); cloned if missing.")

    # Build selection
    parser.add_argument("--skip-qt515", action="store_true", help="Skip Qt 5.15 completely.")
    parser.add_argument("--skip-qt65", action="store_true", help="Skip Qt 6.5 completely.")
    parser.add_argument("--skip-qt68", action="store_true", help="Skip Qt 6.8 completely.")

    # Cleanup / dry run
    parser.add_argument("--clean-build-dirs", action="store_true",
                        help="Remove build directories after successful installation.")
    parser.add_argument("--dry-run", action="store_true",
                        help="Print git/configure/build commands without running them "
                             "(needs existing, initialised worktrees; no Xcode switching).")

    if is_windows():
        win = parser.add_argument_group("Windows")
        win.add_argument("--toolchain", choices=["mingw", "msvc"], default=None,
                         help="Compiler toolchain to use (required).")
        win.add_argument("--msys2-path", type=Path, default=None,
                         help="Path to MSYS2 root (default: C:\\msys64). "
                              "The script uses <msys2>/mingw64/bin for tools.")
    else:
        unix = parser.add_argument_group("Linux / macOS")
        unix.add_argument("--skip-desktop", action="store_true", help="Skip all desktop builds.")
        unix.add_argument("--skip-android", action="store_true", help="Skip all Android builds.")
        unix.add_argument("--android-sdk", type=Path, default=None,
                          help="Android SDK path (or env ANDROID_HOME [or ANDROID_SDK/ANDROID_SDK_ROOT]).")
        unix.add_argument("--android-ndk", type=Path, default=None,
                          help="Android NDK path (or env ANDROID_NDK).")
        unix.add_argument("--java-home-11", type=Path, default=None, dest="java_home_11",
                          help="JAVA_HOME for OpenJDK 11 (used for Qt 5.15).")
        unix.add_argument("--java-home-17", type=Path, default=None, dest="java_home_17",
                          help="JAVA_HOME for OpenJDK 17 (used for Qt 6.x).")
    return parser


def main() -> None:
    args = build_parser().parse_args()
    set_dry_run(args.dry_run)
    repo_path = args.repo_path.resolve()

    if is_windows():
        main_windows(args, repo_path)
    elif is_linux() or is_macos():
        main_unix(args, repo_path)
    else:
        die(f"Unsupported host platform: {sys.platform}")


if __name__ == "__main__":
    main()

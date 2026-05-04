#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Build test applications for all available Qt versions, platforms, and architectures.

Discovers Qt installations in a given directory (naming convention from build-qt-unix.py).

For each Qt version found, builds:
    - Desktop (native host platform)
    - Android arm64-v8a
    - Android x86_64

Output layout:
    <o>/qt-{version}/{platform}-{arch}/bin/{app}         - desktop executables
    <o>/qt-{version}/android-{abi}/apk/{app_name}.apk    - Android APKs
"""

from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.constants import REQUIRED_TOOLS
from buildlib.log import set_tag, log, die
from buildlib.platform import detect_host, check_required_tools, find_generator
from buildlib.process import set_quiet
from buildlib.qt import find_qt_installations
from buildlib.multibuild import add_common_args, resolve_android_env, run_build_loop

set_tag("test_apps")

# =============================================================================
# Test-apps-specific helpers
# =============================================================================

def is_built(build_dir: Path) -> bool:
    bin_dir = build_dir / "bin"

    # # Windows desktop apps are not considered complete just because exe files
    # # exist. They must also have been deployed by the CMake windeployqt targets.
    # if build_dir.name.startswith("windows-"):
    #     required_stamps = (
    #         ".qtiva_windeployqt_qtwidgets_app",
    #         ".qtiva_windeployqt_qtwidgets_full_app",
    #         ".qtiva_windeployqt_qtquick_app",
    #         ".qtiva_windeployqt_qtquick_full_app",
    #     )
    #     return bin_dir.is_dir() and all((bin_dir / stamp).is_file() for stamp in required_stamps)

    if bin_dir.is_dir() and any(bin_dir.iterdir()):
        return True
    # For Android: check if any APK exists
    apk_dir = build_dir / "apk"
    if apk_dir.is_dir() and apk_dir.rglob("*.apk"):
        return True
    return False


def collect_apks(build_dir: Path, output_dir: Path, qt_version: str, abi: str) -> None:
    apk_dest = output_dir / f"qt-{qt_version}" / f"android-{abi}" / "apk"
    apk_dest.mkdir(parents=True, exist_ok=True)

    # Collect all paths first to avoid rglob picking up our own copies
    # (apk_dest is inside build_dir, so the lazy generator would find them)
    apk_paths = [
        p for p in build_dir.rglob("*.apk")
        if apk_dest not in p.parents
        and not p.name.startswith("android-build")  # skip Gradle intermediates
    ]

    for apk_path in apk_paths:
        # Qt5 QtAndroidCMake: <build>/<target>-<abi>/build/outputs/apk/.../<n>.apk
        # Qt6: <build>/android-build/build/outputs/apk/.../<n>.apk
        dest = apk_dest / apk_path.name
        if dest.exists():
            dest.unlink()
        shutil.copy2(apk_path, dest)
        log(f"  APK: {dest}")


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(
        prog="build-test-apps.py",
        description="Build qtiva test applications for all Qt versions and platforms.",
    )
    add_common_args(parser)

    args = parser.parse_args()

    set_quiet(args.quiet)

    source_dir = args.source_dir.resolve()
    output_dir = args.output_dir.resolve()

    if not source_dir.is_dir():
        die(f"Source directory does not exist: {source_dir}")

    output_dir.mkdir(parents=True, exist_ok=True)

    check_required_tools(REQUIRED_TOOLS)

    host_platform, host_arch = detect_host()
    log(f"Host: {host_platform}-{host_arch}")

    generator = find_generator()
    log(f"CMake generator: {generator or '(default)'}")

    qt_installs = find_qt_installations(args.qt_installs_dir.resolve())
    if not qt_installs:
        die(f"No Qt installations found in: {args.qt_installs_dir}")

    skip_android, android_env = resolve_android_env(
        args.skip_android, qt_installs, args.android_sdk, args.android_ndk, args.java_home,
    )

    def on_android_built(build_dir: Path, qt_version: str, platform: str, arch: str) -> None:
        collect_apks(build_dir, output_dir, qt_version, arch)

    run_build_loop(
        source_dir=source_dir,
        output_dir=output_dir,
        qt_installs=qt_installs,
        android_env=android_env,
        host_platform=host_platform,
        host_arch=host_arch,
        generator=generator,
        cmake_build_type="RelWithDebInfo",
        force=args.force,
        skip_desktop=args.skip_desktop,
        skip_android=skip_android,
        is_built_fn=is_built,
        android_extra_cmake_args=["-DAPK_BUILD_TYPE=debug"],
        on_android_built=on_android_built,
    )

    log(f"All builds in: {output_dir}")


if __name__ == "__main__":
    main()

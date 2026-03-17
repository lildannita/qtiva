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
import subprocess
import sys
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple

# ---------------------------------------------------------------------------
# Add tools/ to sys.path so that `buildlib` is importable
# ---------------------------------------------------------------------------
_SCRIPT_DIR = Path(__file__).resolve().parent
_TOOLS_DIR = _SCRIPT_DIR.parent.parent / "tools"
sys.path.insert(0, str(_TOOLS_DIR))

from buildlib.log import set_tag, log, warn, die
from buildlib.platform import detect_host, which, check_required_tools, find_generator
from buildlib.process import run
from buildlib.android import (
    resolve_android_sdk,
    resolve_android_ndk,
    detect_ndk_version,
    make_android_env,
    log_android_env,
)
from buildlib.java import JAVA_VERSION_FOR_APPS, find_java_home
from buildlib.qt import find_qt_installations, qt_major_from_version

set_tag("test_apps")

# =============================================================================
# Constants
# =============================================================================

REQUIRED_TOOLS: Final[Tuple[str, ...]] = ("cmake",)

ANDROID_ABIS: Final[Tuple[str, ...]] = ("arm64-v8a", "x86_64")

# These must match the values in CMakePresets.json
ANDROID_NATIVE_API_LEVEL: Final[str] = "24"
ANDROID_NDK_VERSION: Final[str] = "25.2.9519653"

QT6_VERSION_MAJOR: Final[int] = 6
QT5_VERSION_MAJOR: Final[int] = 5

# =============================================================================
# Build functions
# =============================================================================

def cmake_configure(
    source_dir: Path,
    build_dir: Path,
    extra_args: List[str],
    qt6_install: Optional[Path],
    generator: Optional[str] = None,
    env: Optional[Dict[str, str]] = None,
) -> None:
    cmake = "cmake"
    if qt6_install:
        qt_cmake = qt6_install / "bin" / "qt-cmake"
        if not qt_cmake.is_file():
            die(f"qt-cmake (Qt6) not found: {qt_cmake}")
            return None  # unreachable
        cmake = str(qt_cmake)

    cmd = [cmake, "-S", str(source_dir), "-B", str(build_dir)]
    if generator:
        cmd += ["-G", generator]
    cmd += extra_args
    run(cmd, env=env)


def cmake_build(build_dir: Path, env: Optional[Dict[str, str]] = None) -> None:
    # Use a single job to avoid parallel Android packaging/Gradle conflicts
    run(["cmake", "--build", str(build_dir), "--parallel", "1"], env=env)


def is_built(build_dir: Path) -> bool:
    bin_dir = build_dir / "bin"
    if bin_dir.is_dir() and any(bin_dir.iterdir()):
        return True
    # For Android: check if any APK exists
    apk_dir = build_dir / "bin"
    if apk_dir.is_dir() and apk_dir.rglob("*.apk"):
        return True
    return False


def build_desktop(
    source_dir: Path,
    output_dir: Path,
    qt_install: Path,
    qt_version: str,
    host_platform: str,
    host_arch: str,
    generator: Optional[str],
    force: bool = False,
) -> Path:
    qt_major = qt_major_from_version(qt_version)
    platform_tag = f"{host_platform}-{host_arch}"
    build_dir = output_dir / f"qt-{qt_version}" / platform_tag

    if not force and is_built(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Desktop: Qt {qt_version} | {platform_tag}")

    args = [
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
    ]

    if qt_major == QT6_VERSION_MAJOR:
        cmake_configure(source_dir, build_dir, args, qt_install, generator)
    elif qt_major == QT5_VERSION_MAJOR:
        args += [
            f"-DCMAKE_PREFIX_PATH={qt_install}",
        ]
        cmake_configure(source_dir, build_dir, args, None, generator)
    else:
        die(f"Unknown Qt major version: {qt_major}")

    cmake_build(build_dir)
    return build_dir


def build_android(
    source_dir: Path,
    output_dir: Path,
    qt_install: Path,
    qt_version: str,
    android_abi: str,
    android_ndk: Path,
    android_sdk: Path,
    java_home: Path,
    ndk_version: str,
    generator: Optional[str],
    force: bool = False,
) -> Optional[Path]:
    qt_major = qt_major_from_version(qt_version)
    platform_tag = f"android-{android_abi}"
    build_dir = output_dir / f"qt-{qt_version}" / platform_tag

    if not force and is_built(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Android: Qt {qt_version} | {platform_tag}")

    # Prepare environment for cmake + subsequent Gradle (androiddeployqt)
    env = make_android_env(android_sdk, android_ndk, java_home)
    log_android_env(env, f"qt-{qt_version}/{platform_tag}")

    args = [
        f"-DANDROID_ABI={android_abi}",
        f"-DANDROID_NATIVE_API_LEVEL={ANDROID_NATIVE_API_LEVEL}",
        "-DANDROID_STL=c++_shared",
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
    ]

    if qt_major == QT6_VERSION_MAJOR:
        args += [
            f"-DANDROID_SDK_ROOT={android_sdk}",
            f"-DANDROID_NDK_ROOT={android_ndk}",
        ]
        cmake_configure(source_dir, build_dir, args, qt_install, generator, env=env)
    elif qt_major == QT5_VERSION_MAJOR:
        toolchain = android_ndk / "build" / "cmake" / "android.toolchain.cmake"
        if not toolchain.is_file():
            die(f"NDK toolchain not found: {toolchain}")
            return None # unreachable
        args += [
            f"-DANDROID_NDK_VERSION={ndk_version}",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            f"-DCMAKE_FIND_ROOT_PATH={qt_install}",
            "-DAPK_BUILD_TYPE=debug",
        ]
        cmake_configure(source_dir, build_dir, args, None, generator, env=env)
    else:
        die(f"Unknown Qt major version: {qt_major}")

    cmake_build(build_dir, env=env)
    return build_dir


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
    parser.add_argument(
        "--qt-installs-dir",
        type=Path,
        required=True,
        help="Root directory containing Qt installations (Qt-5.15.18, Qt-6.8.3, etc.).",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        required=True,
        help="Output directory for all builds.",
    )
    parser.add_argument(
        "--source-dir",
        type=Path,
        default=_SCRIPT_DIR,
        help="Path to test_apps source directory (default: directory of this script).",
    )
    parser.add_argument(
        "--android-sdk",
        type=Path,
        default=None,
        help="Android SDK path (or env ANDROID_HOME [or ANDROID_SDK/ANDROID_SDK_ROOT]).",
    )
    parser.add_argument(
        "--android-ndk",
        type=Path,
        default=None,
        help="Android NDK path (or env ANDROID_NDK).",
    )
    parser.add_argument(
        "--java-home",
        type=Path,
        default=None,
        help="JAVA_HOME for OpenJDK 17",
    )
    parser.add_argument("--skip-desktop", action="store_true", help="Skip desktop builds")
    parser.add_argument("--skip-android", action="store_true", help="Skip Android builds")
    parser.add_argument("--force", action="store_true", help="Rebuild even if already built")

    args = parser.parse_args()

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

    # --- Android SDK/NDK/Java -------------------------------------------------
    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    java_home: Optional[Path] = None
    ndk_version = ANDROID_NDK_VERSION

    if not args.skip_android:
        # Check if any Qt version has an Android install
        has_android_qt = any("android" in installs for installs in qt_installs.values())
        if not has_android_qt:
            log("No Qt Android installations found - skipping Android builds")
            args.skip_android = True

    if not args.skip_android:
        try:
            android_sdk = resolve_android_sdk(args.android_sdk)
        except SystemExit:
            warn("Android SDK not found - skipping Android builds")
            args.skip_android = True

    if not args.skip_android:
        try:
            android_ndk = resolve_android_ndk(args.android_ndk)
        except SystemExit:
            warn("Android NDK not found - skipping Android builds")
            args.skip_android = True

    if not args.skip_android and android_ndk:
        ndk_version = detect_ndk_version(android_ndk)
        log(f"Android SDK: {android_sdk}")
        log(f"Android NDK: {android_ndk} (version {ndk_version})")

        try:
            java_home = find_java_home(JAVA_VERSION_FOR_APPS, args.java_home)
            log(f"Java home: {java_home}")
        except SystemExit:
            warn("Java 17 not found - skipping Android builds (Gradle requires Java)")
            args.skip_android = True

    # --- Build loop -----------------------------------------------------------
    for qt_version, installs in sorted(qt_installs.items()):
        # Desktop build
        if not args.skip_desktop:
            desktop_install = installs.get("desktop")
            if not desktop_install:
                warn(f"No Android install for Qt {qt_version} / {abi} - skipping")
            else:
                try:
                    build_desktop(
                        source_dir=source_dir,
                        output_dir=output_dir,
                        qt_install=desktop_install,
                        qt_version=qt_version,
                        host_platform=host_platform,
                        host_arch=host_arch,
                        generator=generator,
                        force=args.force,
                    )
                except subprocess.CalledProcessError as e:
                    warn(f"Desktop build failed for Qt {qt_version}: {e}")

        # Android builds
        qt_major = qt_major_from_version(qt_version)
        if not args.skip_android:
            for abi in ANDROID_ABIS:
                if qt_major == QT6_VERSION_MAJOR:
                    android_install = installs.get(f"android-{abi}")
                elif qt_major == QT5_VERSION_MAJOR:
                    android_install = installs.get("android")
                else:
                    die(f"Unknown Qt major version: {qt_major}")
                
                if not android_install:
                    warn(f"No Android install for Qt {qt_version} / {abi} - skipping")
                    continue

                try:
                    bd = build_android(
                        source_dir=source_dir,
                        output_dir=output_dir,
                        qt_install=android_install,
                        qt_version=qt_version,
                        android_abi=abi,
                        android_ndk=android_ndk,
                        android_sdk=android_sdk,
                        java_home=java_home,
                        ndk_version=ndk_version,
                        generator=generator,
                        force=args.force,
                    )
                    if bd:
                        collect_apks(bd, output_dir, qt_version, abi)
                except subprocess.CalledProcessError as e:
                    warn(f"Android build failed for Qt {qt_version} / {abi}: {e}")

    log("Done.")
    log(f"All builds in: {output_dir}")


if __name__ == "__main__":
    main()

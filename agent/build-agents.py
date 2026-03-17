#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Build agent shared libraries for all available Qt versions, platforms, and architectures.

Discovers Qt installations in a given directory (naming convention from build-qt-unix.py).

For each Qt version found, builds:
    - Desktop (native host platform)
    - Android arm64-v8a
    - Android x86_64

Output layout (intermediate builds):
    <o>/qt-{version}/{platform}-{arch}/lib/libqtiva-agent-...  - build trees

Output layout (collected libraries):
    <o>/lib/libqtiva-agent-{platform}-{arch}-qt{major}{minor}.{ext}
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Optional

# ---------------------------------------------------------------------------
# Add tools/ to sys.path so that `buildlib` is importable
# ---------------------------------------------------------------------------
_SCRIPT_DIR = Path(__file__).resolve().parent
_TOOLS_DIR = _SCRIPT_DIR.parent / "tools"
sys.path.insert(0, str(_TOOLS_DIR))

from buildlib.constants import (
    REQUIRED_TOOLS,
    ANDROID_ABIS,
    ANDROID_NATIVE_API_LEVEL,
    ANDROID_NDK_VERSION,
    QT6_VERSION_MAJOR,
    QT5_VERSION_MAJOR,
)
from buildlib.log import set_tag, log, warn, die
from buildlib.platform import detect_host, check_required_tools, find_generator
from buildlib.cmake import cmake_configure, cmake_build, qt_cmake_arg
from buildlib.android import (
    resolve_android_sdk,
    resolve_android_ndk,
    detect_ndk_version,
    make_android_env,
    log_android_env,
)
from buildlib.java import JAVA_VERSION_FOR_APPS, find_java_home
from buildlib.qt import find_qt_installations, qt_major_from_version

set_tag("agents")

# =============================================================================
# Build functions
# =============================================================================

def is_built(build_dir: Path) -> bool:
    lib_dir = build_dir / "lib"
    if not lib_dir.is_dir():
        return False
    # Check for any shared library
    for ext in ("*.so", "*.dylib", "*.dll"):
        if list(lib_dir.glob(ext)):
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
) -> Optional[Path]:
    qt_major = qt_major_from_version(qt_version)
    platform_tag = f"{host_platform}-{host_arch}"
    build_dir = output_dir / f"qt-{qt_version}" / platform_tag
    qt_cmake_arg_str = qt_cmake_arg(qt_install, qt_major)

    if not force and is_built(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Desktop: Qt {qt_version} | {platform_tag}")
    args = [
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        qt_cmake_arg_str,
    ]
    cmake_configure(
        source_dir=source_dir,
        build_dir=build_dir,
        extra_args=args,
        qt6_install=qt_install if qt_major == QT6_VERSION_MAJOR else None,
        generator=generator,
    )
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
    qt_cmake_arg_str = qt_cmake_arg(qt_install, qt_major)

    if not force and is_built(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Android: Qt {qt_version} | {platform_tag}")

    # Prepare environment for cmake
    env = make_android_env(android_sdk, android_ndk, java_home)
    log_android_env(env, f"qt-{qt_version}/{platform_tag}")

    args = [
        f"-DANDROID_ABI={android_abi}",
        f"-DANDROID_NATIVE_API_LEVEL={ANDROID_NATIVE_API_LEVEL}",
        "-DANDROID_STL=c++_shared",
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        qt_cmake_arg_str,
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
            return None  # unreachable
        args += [
            f"-DANDROID_NDK_VERSION={ndk_version}",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            f"-DCMAKE_FIND_ROOT_PATH={qt_install}", # required by CMake for Qt-5.15-Android
        ]
        cmake_configure(source_dir, build_dir, args, None, generator, env=env)
    else:
        die(f"Unknown Qt major version: {qt_major}")

    cmake_build(build_dir, env=env)

    return build_dir


def collect_agents(build_dir: Path, lib_dir: Path) -> None:
    """Copy built agent libraries from a build tree into the flat output directory."""
    src_lib = build_dir / "lib"
    if not src_lib.is_dir():
        die(f"Directory for libs doesn't exist: {src_lib}")
        return # unreachable

    for ext in ("*.so", "*.dylib", "*.dll"):
        for lib_path in src_lib.glob(ext):
            dest = lib_dir / lib_path.name
            if dest.exists():
                dest.unlink()
            shutil.copy2(lib_path, dest)
            log(f"  Agent: {dest}")


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(
        prog="build-agents.py",
        description="Build qtiva agent libraries for all Qt versions and platforms.",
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
        help="Path to agent source directory (default: directory of this script).",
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

    # Final collected libraries go here
    lib_dir = output_dir / "lib"
    lib_dir.mkdir(parents=True, exist_ok=True)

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
            warn("Java 17 not found - skipping Android builds")
            args.skip_android = True

    # --- Build loop -----------------------------------------------------------
    for qt_version, installs in sorted(qt_installs.items()):
        # Desktop build
        if not args.skip_desktop:
            desktop_install = installs.get("desktop")
            if not desktop_install:
                warn(f"No desktop install for Qt {qt_version} - skipping")
            else:
                try:
                    bd = build_desktop(
                        source_dir=source_dir,
                        output_dir=output_dir,
                        qt_install=desktop_install,
                        qt_version=qt_version,
                        host_platform=host_platform,
                        host_arch=host_arch,
                        generator=generator,
                        force=args.force,
                    )
                    if bd:
                        collect_agents(bd, lib_dir)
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
                        collect_agents(bd, lib_dir)
                except subprocess.CalledProcessError as e:
                    warn(f"Android build failed for Qt {qt_version} / {abi}: {e}")

    log("Done.")
    log(f"Agent libraries in: {lib_dir}")


if __name__ == "__main__":
    main()

"""Multi-Qt build infrastructure.

Provides common argument parsing, Android environment resolution,
build_desktop / build_android functions, and the main build loop
shared between build-test-apps.py and build-agents.py.
"""

from __future__ import annotations

import argparse
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, List, Optional

from buildlib.constants import (
    REQUIRED_TOOLS,
    ANDROID_ABIS,
    ANDROID_NATIVE_API_LEVEL,
    ANDROID_NDK_VERSION,
    QT6_VERSION_MAJOR,
    QT5_VERSION_MAJOR,
)
from buildlib.cmake import cmake_configure, cmake_build, qt_cmake_arg
from buildlib.log import log, warn, die
from buildlib.platform import detect_host, check_required_tools, find_generator
from buildlib.android import (
    resolve_android_sdk,
    resolve_android_ndk,
    detect_ndk_version,
    make_android_env,
    log_android_env,
)
from buildlib.java import JAVA_VERSION_FOR_APPS, find_java_home
from buildlib.qt import find_qt_installations, qt_major_from_version


# =============================================================================
# Types
# =============================================================================

# Callback: (build_dir, qt_version, platform, arch) -> None
PostBuildFn = Callable[[Path, str, str, str], None]

# Callback: (build_dir) -> bool
IsBuiltFn = Callable[[Path], bool]


@dataclass
class AndroidEnv:
    sdk: Path
    ndk: Path
    java_home: Path
    ndk_version: str


# =============================================================================
# Argument parsing
# =============================================================================

def add_common_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--qt-installs-dir",
        type=Path,
        required=True,
        help="Root directory containing Qt installations (Qt-5.15.19, Qt-6.8.5, etc.).",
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
        required=True,
        help="Path to source directory (default: directory of the calling script).",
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
    parser.add_argument(
        "--quiet",
        action="store_true",
        default=False,
        help="Run commands in quiet mode",
    )


# =============================================================================
# Android environment resolution
# =============================================================================

def resolve_android_env(
    skip_android: bool,
    qt_installs: Dict[str, Dict[str, Path]],
    cli_sdk: Optional[Path],
    cli_ndk: Optional[Path],
    cli_java: Optional[Path],
) -> tuple[bool, Optional[AndroidEnv]]: # (skip_android, android_env)
    if skip_android:
        return True, None

    has_android_qt = any("android" in installs for installs in qt_installs.values())
    if not has_android_qt:
        log("No Qt Android installations found - skipping Android builds")
        return True, None

    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    java_home: Optional[Path] = None

    try:
        android_sdk = resolve_android_sdk(cli_sdk)
    except SystemExit:
        warn("Android SDK not found - skipping Android builds")
        return True, None

    try:
        android_ndk = resolve_android_ndk(cli_ndk)
    except SystemExit:
        warn("Android NDK not found - skipping Android builds")
        return True, None

    ndk_version = detect_ndk_version(android_ndk)
    log(f"Android SDK: {android_sdk}")
    log(f"Android NDK: {android_ndk} (version {ndk_version})")

    try:
        java_home = find_java_home(JAVA_VERSION_FOR_APPS, cli_java)
        log(f"Java home: {java_home}")
    except SystemExit:
        warn("Java 17 not found - skipping Android builds")
        return True, None

    return False, AndroidEnv(
        sdk=android_sdk,
        ndk=android_ndk,
        java_home=java_home,
        ndk_version=ndk_version,
    )


# =============================================================================
# Build functions
# =============================================================================

def build_desktop(
    source_dir: Path,
    output_dir: Path,
    qt_install: Path,
    qt_version: str,
    qt_major: int,
    host_platform: str,
    host_arch: str,
    generator: Optional[str],
    cmake_build_type: str,
    is_built_fn: IsBuiltFn,
    force: bool = False,
) -> Optional[Path]:
    platform_tag = f"{host_platform}-{host_arch}"
    build_dir = output_dir / f"qt-{qt_version}" / platform_tag

    if not force and is_built_fn(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Desktop: Qt {qt_version} | {platform_tag}")
    args = [
        f"-DCMAKE_BUILD_TYPE={cmake_build_type}",
        qt_cmake_arg(qt_install, qt_major),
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
    qt_major: int,
    android_abi: str,
    android_env: AndroidEnv,
    generator: Optional[str],
    cmake_build_type: str,
    extra_cmake_args: List[str],
    is_built_fn: IsBuiltFn,
    force: bool = False,
) -> Optional[Path]:
    platform_tag = f"android-{android_abi}"
    build_dir = output_dir / f"qt-{qt_version}" / platform_tag

    if not force and is_built_fn(build_dir):
        log(f"Skip (already built): qt-{qt_version}/{platform_tag}")
        return build_dir

    log(f"Android: Qt {qt_version} | {platform_tag}")

    env = make_android_env(android_env.sdk, android_env.ndk, android_env.java_home)
    log_android_env(env, f"qt-{qt_version}/{platform_tag}")

    args = [
        f"-DANDROID_ABI={android_abi}",
        f"-DANDROID_NATIVE_API_LEVEL={ANDROID_NATIVE_API_LEVEL}",
        "-DANDROID_STL=c++_shared",
        f"-DCMAKE_BUILD_TYPE={cmake_build_type}",
        qt_cmake_arg(qt_install, qt_major),
    ] + extra_cmake_args

    if qt_major == QT6_VERSION_MAJOR:
        args += [
            f"-DANDROID_SDK_ROOT={android_env.sdk}",
            f"-DANDROID_NDK_ROOT={android_env.ndk}",
        ]
        cmake_configure(source_dir, build_dir, args, qt_install, generator, env=env)
    elif qt_major == QT5_VERSION_MAJOR:
        toolchain = android_env.ndk / "build" / "cmake" / "android.toolchain.cmake"
        if not toolchain.is_file():
            die(f"NDK toolchain not found: {toolchain}")
            return None  # unreachable
        args += [
            f"-DANDROID_NDK_VERSION={android_env.ndk_version}",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            f"-DCMAKE_FIND_ROOT_PATH={qt_install}",  # required by CMake for Qt-5.15-Android
        ]
        cmake_configure(source_dir, build_dir, args, None, generator, env=env)
    else:
        die(f"Unknown Qt major version: {qt_major}")

    cmake_build(build_dir, env=env)

    return build_dir


# =============================================================================
# Build loop
# =============================================================================

def run_build_loop(
    source_dir: Path,
    output_dir: Path,
    qt_installs: Dict[str, Dict[str, Path]],
    android_env: Optional[AndroidEnv],
    host_platform: str,
    host_arch: str,
    generator: Optional[str],
    cmake_build_type: str,
    force: bool,
    skip_desktop: bool,
    skip_android: bool,
    is_built_fn: IsBuiltFn,
    android_extra_cmake_args: Optional[List[str]] = None,
    on_desktop_built: Optional[PostBuildFn] = None,
    on_android_built: Optional[PostBuildFn] = None,
) -> None:
    """Iterate over all Qt installations and run desktop/android builds."""
    extra_android = android_extra_cmake_args or []

    for qt_version, installs in sorted(qt_installs.items()):
        qt_major = qt_major_from_version(qt_version)

        # Desktop build
        if not skip_desktop:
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
                        qt_major=qt_major,
                        host_platform=host_platform,
                        host_arch=host_arch,
                        generator=generator,
                        cmake_build_type=cmake_build_type,
                        is_built_fn=is_built_fn,
                        force=force,
                    )
                    if bd and on_desktop_built:
                        on_desktop_built(bd, qt_version, host_platform, host_arch)
                except subprocess.CalledProcessError as e:
                    warn(f"Desktop build failed for Qt {qt_version}: {e}")

        # Android builds
        if not skip_android and android_env:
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
                        qt_major=qt_major,
                        android_abi=abi,
                        android_env=android_env,
                        generator=generator,
                        cmake_build_type=cmake_build_type,
                        extra_cmake_args=extra_android,
                        is_built_fn=is_built_fn,
                        force=force,
                    )
                    if bd and on_android_built:
                        on_android_built(bd, qt_version, "android", abi)
                except subprocess.CalledProcessError as e:
                    warn(f"Android build failed for Qt {qt_version} / {abi}: {e}")

    log("Done.")
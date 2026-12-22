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
from typing import Callable, List, Optional

from buildlib.constants import (
    REQUIRED_TOOLS,
    ANDROID_NATIVE_API_LEVEL,
    ANDROID_NDK_VERSION,
    QT6_VERSION_MAJOR,
    QT5_VERSION_MAJOR,
)
from buildlib.cmake import cmake_configure, cmake_build, qt_cmake_arg
from buildlib.log import log, warn, die
from buildlib.platform import detect_host, check_required_tools, find_generator, JOBS
from buildlib.android import (
    resolve_android_sdk,
    resolve_android_ndk,
    detect_ndk_version,
    make_android_env,
    log_android_env,
)
from buildlib.java import JAVA_VERSION_FOR_APPS, find_java_home
from buildlib.qt import (
    KIND_ANDROID,
    KIND_DESKTOP,
    QtTarget,
    add_qt_search_args,
    apply_disabled_kinds,
    disabled_kinds,
    load_qt_targets,
    log_qt_targets,
    parse_android_abis,
    resolve_qt_targets,
)


# =============================================================================
# Types
# =============================================================================

# Callback: (build_dir, target) -> None
PostBuildFn = Callable[[Path, QtTarget], None]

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
        "--qt-installs-file",
        type=Path,
        default=None,
        help="Qt build targets written by find-qt.py (instead of --qt-search-dir / --qt-dir).",
    )
    add_qt_search_args(parser)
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
    parser.add_argument(
        "--android-api-level",
        default=ANDROID_NATIVE_API_LEVEL,
        help=f"Android native API level (default: {ANDROID_NATIVE_API_LEVEL}).",
    )
    parser.add_argument("--force", action="store_true", help="Rebuild even if already built")
    parser.add_argument(
        "--quiet",
        action="store_true",
        default=False,
        help="Run commands in quiet mode",
    )


def qt_targets_from_args(
    args: argparse.Namespace,
    host_platform: str,
    host_arch: str,
) -> List[QtTarget]:
    if args.qt_installs_file:
        targets = load_qt_targets(args.qt_installs_file.resolve())
    else:
        targets = resolve_qt_targets(
            search_dirs=args.qt_search_dir,
            qt_dirs=args.qt_dir,
            host_platform=host_platform,
            host_arch=host_arch,
            android_abis=parse_android_abis(args.android_abis),
            disabled_kinds=disabled_kinds(args),
        )
    # A targets file may come from a run with other skip flags.
    apply_disabled_kinds(targets, disabled_kinds(args))
    log_qt_targets(targets)
    return targets


# =============================================================================
# Android environment resolution
# =============================================================================

def resolve_android_env(
    qt_targets: List[QtTarget],
    cli_sdk: Optional[Path],
    cli_ndk: Optional[Path],
    cli_java: Optional[Path],
) -> Optional[AndroidEnv]:
    """Android environment for the Android targets; None if no Android target is built.

    Dies when Android targets are to be built but the environment is incomplete:
    the table of targets promises them, so silently skipping would hide it.
    """
    if not any(t.kind == KIND_ANDROID and not t.skip for t in qt_targets):
        return None

    try:
        android_sdk = resolve_android_sdk(cli_sdk)
        android_ndk = resolve_android_ndk(cli_ndk)
        ndk_version = detect_ndk_version(android_ndk)
        log(f"Android SDK: {android_sdk}")
        log(f"Android NDK: {android_ndk} (version {ndk_version})")
        java_home = find_java_home(JAVA_VERSION_FOR_APPS, cli_java)
        log(f"Java home: {java_home}")
    except SystemExit:
        die(
            "Android targets are enabled but the Android environment is incomplete. "
            "Set the Android SDK / NDK / Java 17 or disable Android builds "
            "(--skip-android, QTIVA_BUILD_ANDROID=OFF in CMake)."
        )
        return None  # unreachable

    return AndroidEnv(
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
    cmake_build(build_dir, JOBS)

    return build_dir


def build_android(
    source_dir: Path,
    output_dir: Path,
    qt_install: Path,
    qt_version: str,
    qt_major: int,
    android_abi: str,
    android_api_level: str,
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
        f"-DANDROID_NATIVE_API_LEVEL={android_api_level}",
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

    # A single job: parallel Android packaging (Gradle) runs conflict
    cmake_build(build_dir, 1, env=env)

    return build_dir


# =============================================================================
# Build loop
# =============================================================================

def run_build_loop(
    source_dir: Path,
    output_dir: Path,
    qt_targets: List[QtTarget],
    android_env: Optional[AndroidEnv],
    generator: Optional[str],
    cmake_build_type: str,
    android_api_level: str,
    force: bool,
    is_built_fn: IsBuiltFn,
    android_extra_cmake_args: Optional[List[str]] = None,
    on_desktop_built: Optional[PostBuildFn] = None,
    on_android_built: Optional[PostBuildFn] = None,
) -> None:
    """Run desktop/android builds for all Qt targets that are not skipped.

    A failed build does not stop the others, but the loop dies at the end
    if any build failed.
    """
    extra_android = android_extra_cmake_args or []
    failed: List[str] = []

    for target in qt_targets:
        if target.skip:
            continue

        on_built: Optional[PostBuildFn] = None
        try:
            if target.kind == KIND_DESKTOP:
                bd = build_desktop(
                    source_dir=source_dir,
                    output_dir=output_dir,
                    qt_install=target.path,
                    qt_version=target.version,
                    qt_major=target.major,
                    host_platform=target.platform,
                    host_arch=target.arch,
                    generator=generator,
                    cmake_build_type=cmake_build_type,
                    is_built_fn=is_built_fn,
                    force=force,
                )
                on_built = on_desktop_built
            elif target.kind == KIND_ANDROID:
                assert android_env is not None  # resolve_android_env() returns it for Android targets
                bd = build_android(
                    source_dir=source_dir,
                    output_dir=output_dir,
                    qt_install=target.path,
                    qt_version=target.version,
                    qt_major=target.major,
                    android_abi=target.arch,
                    android_api_level=android_api_level,
                    android_env=android_env,
                    generator=generator,
                    cmake_build_type=cmake_build_type,
                    extra_cmake_args=extra_android,
                    is_built_fn=is_built_fn,
                    force=force,
                )
                on_built = on_android_built
            else:
                die(f"No build for '{target.kind}' targets: {target.path}")
                return  # unreachable
            if bd and on_built:
                on_built(bd, target)
        except subprocess.CalledProcessError as e:
            name = f"Qt {target.version} / {target.platform}-{target.arch}"
            warn(f"Build failed for {name}: {e}")
            failed.append(name)

    if failed:
        die(f"{len(failed)} build(s) failed: " + ", ".join(failed))
    log("Done.")

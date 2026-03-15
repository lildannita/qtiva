"""Android SDK / NDK resolution and environment setup."""

from __future__ import annotations

import os
from pathlib import Path
from typing import Dict, List, Optional

from buildlib.log import info, log, warn, die
from buildlib.platform import is_linux, is_macos


def android_ndk_host_tag(ndk_path: Path) -> str:
    prebuilt_base = ndk_path / "toolchains" / "llvm" / "prebuilt"
    if not prebuilt_base.is_dir():
        die(f"{prebuilt_base} must be an existing directory")

    for candidate in prebuilt_base.iterdir():
        if candidate.is_dir() and (
            (is_linux() and candidate.name.startswith("linux")) or
            (is_macos() and candidate.name.startswith("darwin"))
        ):
            return candidate.name
    die(f"{prebuilt_base} must contain a directory with a suitable NDK host tag")

    return "unknown"  # unreachable


def resolve_android_sdk(cli_value: Optional[Path]) -> Path:
    if cli_value is not None:
        return cli_value.resolve()
    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT"):
        val = os.environ.get(var, "").strip()
        if val:
            log(f"Using {var}={val}")
            return Path(val).resolve()
    die(
        "Android SDK path is not set. "
        "Use --android-sdk or set ANDROID_HOME / ANDROID_SDK / ANDROID_SDK_ROOT."
    )
    return Path()  # unreachable


def resolve_android_ndk(cli_value: Optional[Path]) -> Path:
    if cli_value is not None:
        return cli_value.resolve()
    val = os.environ.get("ANDROID_NDK", "").strip()
    if val:
        log(f"Using ANDROID_NDK={val}")
        return Path(val).resolve()
    die("Android NDK path is not set. Use --android-ndk or set ANDROID_NDK.")
    return Path()  # unreachable


def detect_ndk_version(android_ndk: Path) -> str:
    props = android_ndk / "source.properties"
    if props.is_file():
        for line in props.read_text().splitlines():
            if line.startswith("Pkg.Revision"):
                return line.split("=")[1].strip()
    # Fallback: try to extract from path  (e.g. .../ndk/25.2.9519653)
    return android_ndk.name


def make_android_env(
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
) -> Dict[str, str]:
    if not android_sdk.is_dir():
        die(f"Android SDK directory does not exist: {android_sdk}")
    if not android_ndk.is_dir():
        die(f"Android NDK directory does not exist: {android_ndk}")

    env = dict(os.environ)  # fresh snapshot every time

    # --- SDK / NDK variables --------------------------------------------------
    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT"):
        env[var] = str(android_sdk)
    env["ANDROID_NDK"] = str(android_ndk)

    # --- JAVA_HOME ------------------------------------------------------------
    env["JAVA_HOME"] = str(java_home)

    # --- PATH -----------------------------------------------------------------
    extra_dirs: List[str] = []

    jbin = java_home / "bin"
    if jbin.is_dir():
        extra_dirs.append(str(jbin))
    else:
        die(f"Java binaries do not exist: {jbin}")

    cmdline = android_sdk / "cmdline-tools" / "latest" / "bin"
    if cmdline.is_dir():
        extra_dirs.append(str(cmdline))
    else:
        warn(f"Android cmdline-tools not found: {cmdline}")

    ptools = android_sdk / "platform-tools"
    if ptools.is_dir():
        extra_dirs.append(str(ptools))
    else:
        warn(f"Android platform-tools not found: {ptools}")

    host_tag = android_ndk_host_tag(android_ndk)
    toolchain_bin = android_ndk / "toolchains" / "llvm" / "prebuilt" / host_tag / "bin"
    if toolchain_bin.is_dir():
        extra_dirs.append(str(toolchain_bin))
    else:
        die(f"NDK toolchain bin not found: {toolchain_bin}")

    original_path = os.environ.get("PATH", "")
    env["PATH"] = os.pathsep.join([*extra_dirs, original_path])

    return env


def log_android_env(env: Dict[str, str], build_name: str) -> None:
    separator = "=" * 72
    info(f"\n{separator}")
    info(f"  Android build environment: {build_name}")
    info(separator)

    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT",
                "ANDROID_NDK", "JAVA_HOME"):
        val = env.get(var, "[not set]")
        info(f"  {var:<24} = {val}")

    info("\n  PATH (effective order):")
    for i, entry in enumerate(env.get("PATH", "").split(os.pathsep), 1):
        # Only show the first entries (our additions) + one "..." for the rest
        if i <= 6:
            marker = ">>> " if i <= 4 else "    "
            info(f"    {marker}{entry}")
        elif i == 7:
            remaining = len(env.get("PATH", "").split(os.pathsep)) - 6
            info(f"        ... ({remaining} more entries from original PATH)")
            break

    info(f"{separator}\n")

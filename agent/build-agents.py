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
import sys
from pathlib import Path

# ---------------------------------------------------------------------------
# Add tools/ to sys.path so that `buildlib` is importable
# ---------------------------------------------------------------------------
_SCRIPT_DIR = Path(__file__).resolve().parent
_TOOLS_DIR = _SCRIPT_DIR.parent / "tools"
sys.path.insert(0, str(_TOOLS_DIR))

from buildlib.constants import REQUIRED_TOOLS
from buildlib.log import set_tag, log, die
from buildlib.platform import detect_host, check_required_tools, find_generator
from buildlib.qt import find_qt_installations
from buildlib.multibuild import add_common_args, resolve_android_env, run_build_loop

set_tag("agents")

# =============================================================================
# Agent-specific helpers
# =============================================================================

def is_built(build_dir: Path) -> bool:
    lib_dir = build_dir / "lib"
    if not lib_dir.is_dir():
        return False
    for ext in ("*.so", "*.dylib", "*.dll"):
        if list(lib_dir.glob(ext)):
            return True
    return False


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
    add_common_args(parser)
    parser.add_argument(
        "--build-type",
        default="RelWithDebInfo",
        choices=["RelWithDebInfo", "Release", "Debug", "MinSizeRel"],
        help="CMake build type (default: RelWithDebInfo).",
    )

    args = parser.parse_args()

    source_dir = (args.source_dir or _SCRIPT_DIR).resolve()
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

    # Final collected libraries go here
    lib_dir = output_dir / "lib"
    lib_dir.mkdir(parents=True, exist_ok=True)

    def on_built(build_dir: Path, qt_version: str, platform_tag: str) -> None:
        collect_agents(build_dir, lib_dir)

    run_build_loop(
        source_dir=source_dir,
        output_dir=output_dir,
        qt_installs=qt_installs,
        android_env=android_env,
        host_platform=host_platform,
        host_arch=host_arch,
        generator=generator,
        cmake_build_type=args.build_type,
        force=args.force,
        skip_desktop=args.skip_desktop,
        skip_android=skip_android,
        is_built_fn=is_built,
        on_desktop_built=on_built,
        on_android_built=on_built,
    )

    log(f"Agent libraries in: {lib_dir}")


if __name__ == "__main__":
    main()

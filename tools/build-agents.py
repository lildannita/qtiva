#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Build agent shared libraries and assemble packs for all available Qt versions,
platforms, and architectures.

Discovers Qt installations in a given directory (naming convention from build-qt-unix.py).

For each Qt version found, builds:
    - Desktop (native host platform)
    - Android arm64-v8a
    - Android x86_64

After building, assembles packs - self-contained directories with the agent library,
Qt runtime dependencies, and a manifest.

Output layout (intermediate builds):
    <o>/qt-{version}/{platform}-{arch}/lib/libqtiva-agent.{ext}  - build trees

Output layout (assembled packs):
    <packs>/qtiva-pack-{platform}-{arch}-qt{major}{minor}/
        manifest.toml
        agent/libqtiva-agent.{ext}
        lib/   - Qt runtime dependencies
        plugins/
        qml/
"""

from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path
from typing import Dict, Optional

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.constants import REQUIRED_TOOLS
from buildlib.log import set_tag, log, die
from buildlib.process import set_quiet
from buildlib.platform import detect_host, check_required_tools, find_generator
from buildlib.qt import find_qt_installations
from buildlib.multibuild import add_common_args, resolve_android_env, run_build_loop
from buildlib.qtdeps import (
    find_readelf,
    find_dumpbin,
    collect_qt_elf_deps,
    collect_qt_macho_deps,
    collect_qt_pe_deps,
    copy_elf_deps,
    copy_macho_deps,
    copy_pe_deps,
)

set_tag("agents")

# =============================================================================
# Helpers
# =============================================================================

def _qt_tag_from_version(qt_version: str) -> tuple[int, int, str]:
    parts = qt_version.split(".")
    major, minor = int(parts[0]), int(parts[1])
    return major, minor, f"qt{major}{minor}"


def _find_qt_install(
    qt_installs: Dict[str, Dict[str, Path]],
    qt_version: str,
    platform: str,
    arch: str,
    qt_major: int,
) -> Optional[Path]:
    installs = qt_installs.get(qt_version)
    if not installs:
        die(f"Qt {qt_version} not found in installations")
        return Path()  # unreachable

    if platform == "android":
        key = f"android-{arch}" if qt_major >= 6 else "android"
    else:
        key = "desktop"

    path = installs.get(key)
    if not path:
        die(f"Qt {qt_version} installation for '{key}' not found")
        return Path()  # unreachable

    return path


def _find_agent_in_build(build_dir: Path, pack_name: str) -> Optional[Path]:
    lib_dir = build_dir / "lib"
    if lib_dir.is_dir():
        for ext in ("*.so", "*.dylib", "*.dll"):
            for p in lib_dir.glob(ext):
                if "qtiva-agent" in p.name:
                    return p

    die(f"No agent library found in {build_dir} (pack: {pack_name})")
    return Path()  # unreachable


# =============================================================================
# Manifest generation
# =============================================================================

def _write_manifest(
    pack_dir: Path,
    pack_id: str,
    platform: str,
    arch: str,
    qt_version: str,
    qt_major: int,
    qt_minor: int,
    core_version: str,
    qt_deps: list[str],
) -> None:
    """Write `manifest.toml` inside the pack directory."""
    deps_lines = ",\n".join(f'    "{d}"' for d in sorted(qt_deps))
    content = (
        f'[pack]\n'
        f'id = "{pack_id}"\n'
        f'platform = "{platform}"\n'
        f'arch = "{arch}"\n'
        f'qt_version = "{qt_version}"\n'
        f'qt_major = {qt_major}\n'
        f'qt_minor = {qt_minor}\n'
        f'qt_deps = [\n{deps_lines}\n]\n'
        f'pack_version = "{core_version}"\n'
        f'core_version = "{core_version}"\n'
    )
    (pack_dir / "manifest.toml").write_text(content)


# =============================================================================
# Pack assembly
# =============================================================================

def assemble_pack(
    build_dir: Path,
    packs_dir: Path,
    qt_installs: Dict[str, Dict[str, Path]],
    qt_version: str,
    platform: str,
    arch: str,
    core_version: str,
    readelf_cmd: Optional[str],
    dumpbin_cmd: Optional[str],
) -> None:
    qt_major, qt_minor, qt_tag = _qt_tag_from_version(qt_version)
    pack_id = f"{platform}-{arch}-{qt_tag}"
    pack_name = f"qtiva-pack-{pack_id}"
    pack_dir = packs_dir / pack_name

    agent_path = _find_agent_in_build(build_dir, pack_name)
    qt_install = _find_qt_install(qt_installs, qt_version, platform, arch, qt_major)

    log(f"Assembling pack: {pack_name}")

    # Clean existing pack
    if pack_dir.exists():
        shutil.rmtree(pack_dir)

    # Create pack structure
    agent_dir = pack_dir / "agent"
    lib_dir = pack_dir / "lib"
    plugins_dir = pack_dir / "plugins"
    qml_dir = pack_dir / "qml"

    agent_dir.mkdir(parents=True)
    lib_dir.mkdir()
    plugins_dir.mkdir()
    qml_dir.mkdir()

    # Copy agent library
    dest_agent = agent_dir / agent_path.name
    shutil.copy2(agent_path, dest_agent)
    log(f"  Agent: {agent_path.name}")

    # Collect and copy Qt dependencies
    dep_names = _collect_and_copy_qt_deps(
        agent_path=agent_path,
        qt_install=qt_install,
        dest_lib_dir=lib_dir,
        platform=platform,
        pack_name=pack_name,
        readelf_cmd=readelf_cmd,
        dumpbin_cmd=dumpbin_cmd,
    )

    # Write manifest
    _write_manifest(
        pack_dir, pack_id, platform, arch, qt_version, qt_major, qt_minor, core_version,
        qt_deps=dep_names,
    )
    log(f"  Manifest written")


def _collect_and_copy_qt_deps(
    agent_path: Path,
    qt_install: Path,
    dest_lib_dir: Path,
    platform: str,
    pack_name: str,
    readelf_cmd: Optional[str],
    dumpbin_cmd: Optional[str],
) -> list[str]:
    qt_lib_dir = qt_install / "lib"
    if not qt_lib_dir.is_dir():
        die(f"Qt lib directory does not exist: {qt_lib_dir} (pack: {pack_name})")

    if platform in ("linux", "android"):
        if not readelf_cmd:
            die(
                f"readelf is required for {platform} pack assembly but was not found "
                f"(pack: {pack_name})"
            )
        deps = collect_qt_elf_deps(agent_path, qt_lib_dir, readelf_cmd)
        if not deps:
            die(f"No Qt dependencies found for agent (pack: {pack_name})")
        log(f"  {len(deps)} Qt dep(s)")
        copy_elf_deps(deps, qt_lib_dir, dest_lib_dir)
        return [Path(d).name for d in deps]

    elif platform == "macos":
        frameworks, dylibs = collect_qt_macho_deps(agent_path, qt_lib_dir)
        total = len(frameworks) + len(dylibs)
        if not total:
            die(f"No Qt dependencies found for agent (pack: {pack_name})")
        log(f"  {total} Qt dep(s) ({len(frameworks)} frameworks, {len(dylibs)} dylibs)")
        copy_macho_deps(frameworks, dylibs, qt_lib_dir, dest_lib_dir)
        return [f"{f}.framework" for f in frameworks] + [Path(d).name for d in dylibs]

    elif platform == "windows":
        # On Windows, Qt DLLs are in bin/, not lib/
        qt_bin_dir = qt_install / "bin"
        if not qt_bin_dir.is_dir():
            die(f"Qt bin directory does not exist: {qt_bin_dir} (pack: {pack_name})")
        if not dumpbin_cmd:
            die(
                f"dumpbin is required for Windows pack assembly but was not found "
                f"(pack: {pack_name})"
            )
        deps = collect_qt_pe_deps(agent_path, qt_bin_dir, dumpbin_cmd)
        if not deps:
            die(f"No Qt dependencies found for agent (pack: {pack_name})")
        log(f"  {len(deps)} Qt dep(s)")
        copy_pe_deps(deps, qt_bin_dir, dest_lib_dir)
        return [Path(d).name for d in deps]

    else:
        die(f"Unknown platform: {platform} (pack: {pack_name})")
        return []  # unreachable


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(
        prog="build-agents.py",
        description="Build qtiva agent libraries and assemble packs.",
    )
    add_common_args(parser)
    parser.add_argument(
        "--build-type",
        default="RelWithDebInfo",
        choices=["RelWithDebInfo", "Release", "Debug", "MinSizeRel"],
        help="CMake build type (default: RelWithDebInfo).",
    )
    parser.add_argument(
        "--packs-dir",
        type=Path,
        required=True,
        help="Output directory for assembled packs.",
    )
    parser.add_argument(
        "--core-version",
        default="0.0.0",
        help="qtiva core version for pack manifests (default: 0.0.0).",
    )

    args = parser.parse_args()

    set_quiet(args.quiet)

    source_dir = args.source_dir.resolve()
    output_dir = args.output_dir.resolve()
    packs_dir = args.packs_dir.resolve()

    if not source_dir.is_dir():
        die(f"Source directory does not exist: {source_dir}")

    output_dir.mkdir(parents=True, exist_ok=True)
    packs_dir.mkdir(parents=True, exist_ok=True)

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

    # Discover dependency analysis tools
    android_ndk = android_env.ndk if android_env else args.android_ndk
    readelf_cmd = find_readelf(android_ndk)
    dumpbin_cmd = find_dumpbin()

    core_version = args.core_version

    def is_built(build_dir: Path) -> bool:
        lib_dir = build_dir / "lib"
        if not lib_dir.is_dir():
            return False
        for ext in ("*.so", "*.dylib", "*.dll"):
            if list(lib_dir.glob(ext)):
                return True
        return False

    def on_built(build_dir: Path, qt_version: str, platform: str, arch: str) -> None:
        assemble_pack(
            build_dir=build_dir,
            packs_dir=packs_dir,
            qt_installs=qt_installs,
            qt_version=qt_version,
            platform=platform,
            arch=arch,
            core_version=core_version,
            readelf_cmd=readelf_cmd,
            dumpbin_cmd=dumpbin_cmd,
        )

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

    log(f"Packs: {packs_dir}")


if __name__ == "__main__":
    main()

"""Qt runtime dependency analysis.

Determines which Qt shared libraries a given binary (agent, daemon, etc.) depends on,
including transitive dependencies. Uses platform-appropriate tools:

    Linux  (desktop + Android cross): readelf -d
    macOS  (desktop):                 otool -L
    macOS  (Android cross):           llvm-readelf from NDK
    Windows:                          TODO (dumpbin /dependents or PE parsing)
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path
from typing import List, Optional, Set, Tuple

from buildlib.log import log, warn, die
from buildlib.platform import which


# =============================================================================
# Tool discovery
# =============================================================================

def find_readelf(android_ndk: Optional[Path] = None) -> Optional[str]:
    """
    Checked in order:
      1. System `readelf` (always works on Linux)
      2. System `llvm-readelf` (e.g. from Homebrew on macOS)
      3. NDK's `llvm-readelf` (if *android_ndk* is provided)
    """
    if which("readelf"):
        return "readelf"
    if which("llvm-readelf"):
        return "llvm-readelf"
    if android_ndk:
        from buildlib.android import android_ndk_host_tag
        host_tag = android_ndk_host_tag(android_ndk)
        ndk_readelf = (
            android_ndk / "toolchains" / "llvm" / "prebuilt" / host_tag / "bin" / "llvm-readelf"
        )
        if ndk_readelf.is_file():
            return str(ndk_readelf)
    return None


def find_dumpbin() -> Optional[str]:
    """Find `dumpbin.exe` for PE dependency analysis (Windows only).

    TODO: implement proper discovery via vswhere or VS Developer environment.
    """
    if which("dumpbin"):
        return "dumpbin"
    return None


# =============================================================================
# Low-level extraction
# =============================================================================

def get_elf_needed(so_path: Path, readelf_cmd: str) -> List[str]:
    try:
        result = subprocess.run(
            [readelf_cmd, "-d", str(so_path)],
            capture_output=True, text=True, check=True,
        )
    except (subprocess.CalledProcessError, FileNotFoundError) as e:
        warn(f"readelf failed on {so_path.name}: {e}")
        return []

    needed: List[str] = []
    for line in result.stdout.splitlines():
        # Matches both English and localized readelf output:
        #   0x0000000000000001 (NEEDED)  Shared library: [libQt6Core.so.6]
        #   0x0000000000000001 (NEEDED)  Совм. исп. библиотека: [libQt6Core.so.6]
        m = re.search(r"\(NEEDED\)\s+.*\[(.+?)]", line)
        if m:
            needed.append(m.group(1))
    return needed


def get_macho_deps(dylib_path: Path) -> List[str]:
    try:
        result = subprocess.run(
            ["otool", "-L", str(dylib_path)],
            capture_output=True, text=True, check=True,
        )
    except (subprocess.CalledProcessError, FileNotFoundError) as e:
        warn(f"otool failed on {dylib_path.name}: {e}")
        return []

    deps: List[str] = []
    for line in result.stdout.splitlines()[1:]:  # first line is the library id
        line = line.strip()
        if not line:
            continue
        # @rpath/QtCore.framework/Versions/A/QtCore (compatibility version ...)
        dep_path = line.split("(")[0].strip()
        deps.append(dep_path)
    return deps


def get_pe_imports(dll_path: Path, dumpbin_cmd: str) -> List[str]:
    # TODO: parse `dumpbin /dependents <dll_path>` output
    warn(f"PE import extraction not yet implemented (for {dll_path.name})")
    return []


# =============================================================================
# Qt dependency filtering
# =============================================================================

def _is_qt_elf_dep(name: str) -> bool:
    return name.startswith("libQt")


def _is_qt_macho_dep(dep: str) -> bool:
    return "@rpath/Qt" in dep or "@rpath/libQt" in dep


def _is_qt_pe_dep(name: str) -> bool:
    # TODO: check
    return name.startswith("Qt") and name.endswith(".dll")


# =============================================================================
# Transitive collection
# =============================================================================

def collect_qt_elf_deps(
    binary_path: Path,
    qt_lib_dir: Path,
    readelf_cmd: str,
) -> Set[str]:
    direct = [n for n in get_elf_needed(binary_path, readelf_cmd) if _is_qt_elf_dep(n)]
    to_process = set(direct)
    collected: Set[str] = set()

    while to_process:
        lib_name = to_process.pop()
        if lib_name in collected:
            continue
        collected.add(lib_name)

        lib_path = _resolve_elf_in_dir(lib_name, qt_lib_dir)
        if lib_path is None:
            die(f"Qt dep not found in {qt_lib_dir.name}: {lib_name}")
            continue  # unreachable

        sub_needed = [n for n in get_elf_needed(lib_path, readelf_cmd) if _is_qt_elf_dep(n)]
        for dep in sub_needed:
            if dep not in collected:
                to_process.add(dep)

    return collected


def collect_qt_macho_deps(
    binary_path: Path,
    qt_lib_dir: Path,
) -> Tuple[Set[str], Set[str]]:
    """
    Returns `(framework_names, dylib_names)`:
      - framework_names: e.g. `{"QtCore.framework", "QtWidgets.framework"}`
      - dylib_names:     e.g. `{"libQt6Core.6.dylib"}`
    """
    raw_deps = [d for d in get_macho_deps(binary_path) if _is_qt_macho_dep(d)]

    frameworks: Set[str] = set()
    dylibs: Set[str] = set()
    processed_deps: Set[str] = set()
    to_process = list(raw_deps)

    while to_process:
        dep = to_process.pop()
        if dep in processed_deps:
            continue
        processed_deps.add(dep)

        fw_name = _extract_framework_name(dep)
        if fw_name:
            if fw_name in frameworks:
                continue
            frameworks.add(fw_name)
            fw_binary = _find_framework_binary(qt_lib_dir / fw_name)
            if not fw_binary:
                die(f"Framework binary not found inside {qt_lib_dir / fw_name}")
            sub_deps = [d for d in get_macho_deps(fw_binary) if _is_qt_macho_dep(d)]
            to_process.extend(sub_deps)
            continue

        dylib_name = _extract_dylib_name(dep)
        if dylib_name:
            if dylib_name in dylibs:
                continue
            dylibs.add(dylib_name)
            dylib_path = qt_lib_dir / dylib_name
            if not dylib_path.exists():
                die(f"Qt dylib not found: {dylib_path}")
            sub_deps = [d for d in get_macho_deps(dylib_path) if _is_qt_macho_dep(d)]
            to_process.extend(sub_deps)
            continue

        die(f"Unrecognized Qt dependency format: {dep}")

    return frameworks, dylibs


def collect_qt_pe_deps(
    binary_path: Path,
    qt_bin_dir: Path,
    dumpbin_cmd: str,
) -> Set[str]:
    # TODO: transitive resolution similar to collect_qt_elf_deps
    warn(f"PE dependency collection not yet implemented (for {binary_path.name})")
    return set()


# =============================================================================
# Helpers: Mach-O
# =============================================================================

def _extract_framework_name(dep_path: str) -> Optional[str]:
    """Example: @rpath/QtCore.framework/Versions/A/QtCore -> QtCore.framework"""
    m = re.search(r"(Qt\w+\.framework)", dep_path)
    return m.group(1) if m else None


def _extract_dylib_name(dep_path: str) -> Optional[str]:
    """Example: @rpath/libQt6Core.6.dylib -> libQt6Core.6.dylib"""
    m = re.search(r"(libQt\w+\.\d+\.dylib)", dep_path)
    return m.group(1) if m else None


def _find_framework_binary(fw_dir: Path) -> Optional[Path]:
    if not fw_dir.is_dir():
        return None
    versions_dir = fw_dir / "Versions"
    if not versions_dir.is_dir():
        return None
    lib_base = fw_dir.name.replace(".framework", "")
    for entry in sorted(versions_dir.iterdir()):
        if entry.is_dir() and entry.name != "Current":
            binary = entry / lib_base
            if binary.exists():
                return binary
    return None


# =============================================================================
# Helpers: ELF versioned files
# =============================================================================

def _resolve_elf_in_dir(lib_name: str, qt_lib_dir: Path) -> Optional[Path]:
    """Example: `libQt6Core.so.6` -> `libQt6Core.so.6.8.3`"""
    direct = qt_lib_dir / lib_name
    if direct.exists():
        return direct.resolve() if direct.is_symlink() else direct

    candidates = _find_related_files(lib_name, qt_lib_dir)
    real = [c for c in candidates if not c.is_symlink()]
    return real[0] if real else None


def _find_related_files(lib_name: str, qt_lib_dir: Path) -> List[Path]:
    """Find the SONAME file and all its versioned variants."""
    results: List[Path] = []
    for p in qt_lib_dir.iterdir():
        if p.name == lib_name:
            results.append(p)
        elif p.name.startswith(lib_name) and p.name[len(lib_name):].startswith("."):
            results.append(p)
    return sorted(results)


# =============================================================================
# File copying
# =============================================================================

def copy_elf_deps(
    deps: Set[str],
    qt_lib_dir: Path,
    dest_dir: Path,
) -> None:
    dest_dir.mkdir(parents=True, exist_ok=True)

    for lib_name in sorted(deps):
        related = _find_related_files(lib_name, qt_lib_dir)
        if not related:
            die(f"Cannot find {lib_name} in {qt_lib_dir}")
            continue  # unreachable

        for src in related:
            dest = dest_dir / src.name
            if dest.exists() or dest.is_symlink():
                continue
            if src.is_symlink():
                link_target = os.readlink(src)
                os.symlink(link_target, dest)
            else:
                shutil.copy2(src, dest)
            log(f"    {src.name}")


def copy_macho_deps(
    frameworks: Set[str],
    dylibs: Set[str],
    qt_lib_dir: Path,
    dest_dir: Path,
) -> None:
    dest_dir.mkdir(parents=True, exist_ok=True)

    for fw_name in sorted(frameworks):
        src = qt_lib_dir / fw_name
        dest = dest_dir / fw_name
        if dest.exists():
            continue
        if not src.is_dir():
            die(f"Framework not found: {src}")
            continue  # unreachable
        shutil.copytree(src, dest, symlinks=True)
        log(f"    {fw_name}/")

    for dylib_name in sorted(dylibs):
        src = qt_lib_dir / dylib_name
        dest = dest_dir / dylib_name
        if dest.exists():
            continue
        if not src.exists():
            die(f"Dylib not found: {src}")
            continue  # unreachable
        shutil.copy2(src, dest)
        log(f"    {dylib_name}")


def copy_pe_deps(
    deps: Set[str],
    qt_bin_dir: Path,
    dest_dir: Path,
) -> None:
    # TODO: simple shutil.copy2 for each Qt*.dll
    warn(f"PE dependency copying not yet implemented")

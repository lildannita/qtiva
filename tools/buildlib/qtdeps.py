"""Qt runtime dependency analysis.

Determines which Qt shared libraries a given binary (agent, daemon, etc.) depends on,
including transitive dependencies. Uses platform-appropriate tools:

    Linux   (desktop + Android cross): readelf -d
    macOS   (desktop):                 otool -L
    macOS   (Android cross):           llvm-readelf from NDK
    Windows (desktop):                 Pure-Python PE parser
"""

from __future__ import annotations

import os
import re
import shutil
import struct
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

    Not strictly required - the Python-based PE parser works without it.
    Kept for optional use if present.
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


def get_pe_imports(dll_path: Path) -> List[str]:
    """Extract imported DLL names from a PE file using only Python stdlib.

    Parses the PE import directory to find all DLL names this binary
    depends on.  Works on both PE32 (32-bit) and PE32+ (64-bit) files.
    """
    try:
        data = dll_path.read_bytes()
    except IOError as e:
        warn(f"Cannot read PE file {dll_path.name}: {e}")
        return []

    try:
        return _parse_pe_imports(data, dll_path.name)
    except (struct.error, IndexError, ValueError) as e:
        warn(f"Failed to parse PE file {dll_path.name}: {e}")
        return []


def _parse_pe_imports(data: bytes, filename: str) -> List[str]:
    # DOS header
    if data[:2] != b"MZ":
        warn(f"Not a valid PE file (no MZ signature): {filename}")
        return []

    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]

    # PE signature
    if data[pe_offset:pe_offset + 4] != b"PE\0\0":
        warn(f"Not a valid PE file (no PE signature): {filename}")
        return []

    # COFF header (starts right after PE signature)
    coff_offset = pe_offset + 4
    num_sections = struct.unpack_from("<H", data, coff_offset + 2)[0]
    optional_header_size = struct.unpack_from("<H", data, coff_offset + 16)[0]

    # Optional header
    opt_offset = coff_offset + 20
    opt_magic = struct.unpack_from("<H", data, opt_offset)[0]

    if opt_magic == 0x10B:       # PE32
        data_dir_offset = opt_offset + 96
    elif opt_magic == 0x20B:     # PE32+ (64-bit)
        data_dir_offset = opt_offset + 112
    else:
        warn(f"Unknown PE optional header magic 0x{opt_magic:X}: {filename}")
        return []

    # Import directory is DataDirectory[1] (index 1, each entry is 8 bytes)
    import_rva = struct.unpack_from("<I", data, data_dir_offset + 8)[0]
    import_size = struct.unpack_from("<I", data, data_dir_offset + 12)[0]

    if import_rva == 0 or import_size == 0:
        return []

    # Section table
    section_table_offset = opt_offset + optional_header_size
    sections: List[Tuple[int, int, int, int]] = []
    for i in range(num_sections):
        off = section_table_offset + i * 40
        sec_vaddr = struct.unpack_from("<I", data, off + 12)[0]
        sec_vsize = struct.unpack_from("<I", data, off + 8)[0]
        sec_raw_size = struct.unpack_from("<I", data, off + 16)[0]
        sec_raw_ptr = struct.unpack_from("<I", data, off + 20)[0]
        sections.append((sec_vaddr, sec_vsize, sec_raw_ptr, sec_raw_size))

    def rva_to_offset(rva: int) -> Optional[int]:
        for vaddr, vsize, raw_ptr, raw_size in sections:
            if vaddr <= rva < vaddr + max(vsize, raw_size):
                return rva - vaddr + raw_ptr
        return None

    # Read import directory table entries (each 20 bytes, null-terminated)
    import_file_offset = rva_to_offset(import_rva)
    if import_file_offset is None:
        warn(f"Could not resolve import directory RVA: {filename}")
        return []

    imports: List[str] = []
    pos = import_file_offset
    while pos + 20 <= len(data):
        entry = data[pos:pos + 20]
        if entry == b"\0" * 20:
            break
        pos += 20

        name_rva = struct.unpack_from("<I", entry, 12)[0]
        if name_rva == 0:
            break

        name_offset = rva_to_offset(name_rva)
        if name_offset is None:
            continue

        # Read null-terminated ASCII string
        end = data.index(b"\0", name_offset)
        try:
            dll_name = data[name_offset:end].decode("ascii")
            imports.append(dll_name)
        except (UnicodeDecodeError, ValueError):
            continue

    return imports


# =============================================================================
# Qt dependency filtering
# =============================================================================

def _is_qt_elf_dep(name: str) -> bool:
    return name.startswith("libQt")


def _is_qt_macho_dep(dep: str) -> bool:
    return "@rpath/Qt" in dep or "@rpath/libQt" in dep


def _is_qt_pe_dep(name: str) -> bool:
    lower = name.lower()
    return lower.startswith("qt") and lower.endswith(".dll")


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
    _dumpbin_cmd: str,
) -> Set[str]:
    """Transitively collect Qt DLL dependencies using the Python PE parser.

    *dumpbin_cmd* is accepted for API compatibility but is not used;
    the pure-Python parser (``get_pe_imports``) is used instead.
    """
    direct = [n for n in get_pe_imports(binary_path) if _is_qt_pe_dep(n)]
    to_process = set(direct)
    collected: Set[str] = set()

    while to_process:
        dll_name = to_process.pop()
        if dll_name in collected:
            continue
        collected.add(dll_name)

        dll_path = _resolve_pe_in_dir(dll_name, qt_bin_dir)
        if dll_path is None:
            die(f"Qt dep not found in {qt_bin_dir.name}: {dll_name}")
            continue  # unreachable

        sub_needed = [n for n in get_pe_imports(dll_path) if _is_qt_pe_dep(n)]
        for dep in sub_needed:
            if dep not in collected:
                to_process.add(dep)

    return collected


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
# Helpers: PE (Windows)
# =============================================================================

def _resolve_pe_in_dir(dll_name: str, qt_bin_dir: Path) -> Optional[Path]:
    """Case-insensitive DLL lookup in a directory."""
    direct = qt_bin_dir / dll_name
    if direct.exists():
        return direct

    lower = dll_name.lower()
    for p in qt_bin_dir.iterdir():
        if p.is_file() and p.name.lower() == lower:
            return p
    return None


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
    dest_dir.mkdir(parents=True, exist_ok=True)

    for dll_name in sorted(deps):
        src = _resolve_pe_in_dir(dll_name, qt_bin_dir)
        if not src:
            die(f"Cannot find {dll_name} in {qt_bin_dir}")
            continue  # unreachable

        dest = dest_dir / src.name
        if dest.exists():
            continue
        shutil.copy2(src, dest)
        log(f"    {src.name}")

#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Build Qt 5.15 / 6.5 / 6.8 from KDE supermodule on Windows (MinGW or MSVC).

TODO: Currently no Android cross-compilation.

Prerequisites
=============

MinGW (--toolchain mingw)
  - MSYS2 with mingw-w64-x86_64-toolchain, mingw-w64-x86_64-cmake,
    mingw-w64-x86_64-ninja, and perl installed.
  - Run from a standard cmd.exe or PowerShell - NOT from an MSYS2 shell.

MSVC (--toolchain msvc)
  - Visual Studio 2022 with "Desktop development with C++" workload.
  - MSYS2 for perl (mingw64/bin must contain perl.exe).
  - Run from a standard cmd.exe or PowerShell - the script detects VS and
    captures the vcvarsall.bat x64 environment automatically.
  - Optional: install jom (parallel nmake) for faster Qt5 builds.

Both toolchains
  - git, perl, cmake, and ninja must be reachable (the script validates this).
  - sh.exe must NOT be in PATH (the script filters it automatically).
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple

# Make `buildlib` importable
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.log import set_tag, log, warn, die, info
from buildlib.platform import is_windows, which, find_windows_make, JOBS
from buildlib.process import run
from buildlib.qtbuild import (
    QT515_SUPER_SHA, QT65_SUPER_SHA, QT68_SUPER_SHA,
    QT515_LABEL, QT65_LABEL, QT68_LABEL,
    WT_QT515_NAME, WT_QT65_NAME, WT_QT68_NAME,
    BUILD_QT_PREFIX_DIRNAME,
    INSTALL_QT_PREFIX_DIRNAME,
    ensure_super_repo, ensure_worktree, run_init_repository, reset_all_submodules,
    apply_patches, clean_build_directory, find_configure,
)

set_tag("qtbuild-win")


# --- Module lists (explicit, not derived from Unix lists) ---------------------
QT5_WINDOWS_MODULES_LIST: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qtgraphicaleffects",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qtremoteobjects",
    "qttranslations",
    "qtquickcontrols",
    "qtquickcontrols2",
    "qtimageformats",
)
QT6_WINDOWS_MODULES_LIST: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qtremoteobjects",
    "qttranslations",
    "qtshadertools",
    "qtimageformats",
)

# --- Configure args (explicit per toolchain / Qt version) ---------------------
QT5_CONFIGURE_WINDOWS_MINGW_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-platform", "win32-g++",
    "-opengl", "desktop",
    "-no-feature-d3d12",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-ftp",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-recheck-all",
    "-skip", "qtwebengine",
    "-skip", "qtwebview",
    "-skip", "qtwayland",
)
QT5_CONFIGURE_WINDOWS_MSVC_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-platform", "win32-msvc",
    "-opengl", "desktop",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-ftp",
    "-no-feature-schannel",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-recheck-all",
    "-skip", "qtwebengine",
    "-skip", "qtwebview",
    "-skip", "qtwayland",
)
QT6_CONFIGURE_WINDOWS_ARGS: Final[Tuple[str, ...]] = (
    "-release",
    "-opensource",
    "-confirm-license",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-schannel",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-no-feature-clangcpp",
    "-no-feature-clang",
    "-skip", "qtwebengine",
    "-skip", "qtwebview",
    "-skip", "qtwayland",
)

# --- Windows toolchain roots --------------------------------------------------
# Keep MinGW and MSVC builds in separate sibling directories of the Qt supermodule
# repository.  This lets install/build directory names stay toolchain-neutral.
TOOLCHAIN_ROOT_MINGW: Final[str] = "MinGW"
TOOLCHAIN_ROOT_MSVC: Final[str] = "MSVC"

# --- Required tools -----------------------------------------------------------
REQUIRED_TOOLS_MINGW: Final[Tuple[str, ...]] = (
    "git", "perl", "cmake", "ninja", "gcc", "g++", "mingw32-make",
)
REQUIRED_TOOLS_MSVC: Final[Tuple[str, ...]] = (
    "git", "perl", "cmake", "ninja", "cl", "nmake",
)

# --- MSVC discovery -----------------------------------------------------------
VSWHERE_PATH: Final[Path] = Path(
    r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
)

# --- Default MSYS2 path ------------------------------------------------------
DEFAULT_MSYS2_MINGW_BIN: Final[Path] = Path(r"C:\msys64\mingw64\bin")


# =============================================================================
# Environment preparation
# =============================================================================

def _dedupe_existing_path_entries(entries: List[Path]) -> List[str]:
    """Return existing path entries, de-duplicated case-insensitively."""
    out: List[str] = []
    seen = set()
    for entry in entries:
        if not entry or not entry.is_dir():
            continue
        key = str(entry).lower()
        if key in seen:
            continue
        seen.add(key)
        out.append(str(entry))
    return out


def _env_get_ci(env: Dict[str, str], key: str, default: str = "") -> str:
    """Read an environment variable using Windows-style case-insensitive keys."""
    if key in env:
        return env[key]
    key_lower = key.lower()
    for env_key, value in env.items():
        if env_key.lower() == key_lower:
            return value
    return default


def _env_set_ci(env: Dict[str, str], key: str, value: str) -> None:
    """Set an environment variable while removing differently-cased duplicates."""
    key_lower = key.lower()
    for env_key in list(env):
        if env_key.lower() == key_lower and env_key != key:
            del env[env_key]
    env[key] = value


def _path_entries_from_string(path_str: str) -> List[Path]:
    return [Path(part) for part in path_str.split(os.pathsep) if part]


def _find_git_cmd_dir() -> Optional[Path]:
    """Find a Windows Git directory that does not put sh.exe in PATH.

    Qt 5/qmake builds must not see sh.exe in PATH, so prefer Git for
    Windows' cmd directory or a MinGW-packaged git in mingw64/bin.
    Do not use C:\\msys64\\usr\\bin, because it contains sh.exe.
    """
    candidates: List[Path] = []

    git_from_current_path = shutil.which("git")
    if git_from_current_path:
        candidates.append(Path(git_from_current_path).parent)

    candidates.extend([
        Path(r"C:\Program Files\Git\cmd"),
        Path(r"C:\Program Files (x86)\Git\cmd"),
    ])

    for candidate in candidates:
        if (candidate / "git.exe").is_file() and not (candidate / "sh.exe").is_file():
            return candidate
        
    return None


def _filter_sh_from_path(path_str: str) -> str:
    """Remove directories containing sh.exe from PATH.

    Qt 5 qmake-based builds break when sh.exe is found in PATH -
    it conflicts with cmd.exe shell semantics in Makefile execution.
    """
    filtered: List[str] = []
    removed: List[str] = []
    for d in path_str.split(os.pathsep):
        if not d:
            continue
        if Path(d, "sh.exe").is_file():
            removed.append(d)
        else:
            filtered.append(d)
    if removed:
        log(f"Filtered {len(removed)} PATH entries containing sh.exe:")
        for d in removed:
            log(f"  - {d}")
    return os.pathsep.join(filtered)


def _find_vs_install_path() -> Path:
    """Locate the Visual Studio installation via vswhere."""
    if not VSWHERE_PATH.is_file():
        die(
            f"vswhere.exe not found - ensure Visual Studio is installed.\n"
            f"  Expected: {VSWHERE_PATH}"
        )

    try:
        result = subprocess.run(
            [str(VSWHERE_PATH), "-latest", "-products", "*",
             "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
             "-property", "installationPath"],
            capture_output=True, text=True, check=True,
        )
    except subprocess.CalledProcessError:
        die("vswhere.exe failed - cannot detect Visual Studio installation.")

    path = result.stdout.strip()
    if not path:
        die("No Visual Studio installation with C++ x64 tools found.")
    return Path(path)


def _capture_vcvarsall_env(vs_path: Path) -> Dict[str, str]:
    """Run vcvarsall.bat x64 and capture the resulting environment."""
    vcvarsall = vs_path / "VC" / "Auxiliary" / "Build" / "vcvarsall.bat"
    if not vcvarsall.is_file():
        die(f"vcvarsall.bat not found: {vcvarsall}")

    log(f"Capturing MSVC x64 environment from: {vcvarsall}")
    cmd = f'"{vcvarsall}" x64 && set'
    try:
        result = subprocess.run(
            cmd, shell=True, capture_output=True, text=True, check=True,
        )
    except subprocess.CalledProcessError:
        die("vcvarsall.bat x64 failed - check your Visual Studio installation.")

    env: Dict[str, str] = {}
    for line in result.stdout.splitlines():
        if "=" in line:
            key, _, value = line.partition("=")
            env[key] = value
    return env


def prepare_msvc_env(msys2_mingw_bin: Path) -> Dict[str, str]:
    """Prepare a complete environment for MSVC builds.

    Detects Visual Studio, captures vcvarsall.bat x64 environment,
    adds perl from MSYS2, and filters sh.exe from PATH.
    """
    vs_path = _find_vs_install_path()
    log(f"Visual Studio: {vs_path}")

    env = _capture_vcvarsall_env(vs_path)

    if not msys2_mingw_bin.is_dir():
        die(
            f"MSYS2 MinGW bin directory not found: {msys2_mingw_bin}\n"
            "  Perl from MSYS2 is required for Qt builds.\n"
            "  Install MSYS2 or pass --msys2-path."
        )

    # vcvarsall.bat commonly prints the variable as "Path" rather than "PATH".
    # Treat it case-insensitively, otherwise cl.exe/nmake.exe from the captured
    # Visual Studio environment are accidentally discarded before verification.
    path_entries: List[Path] = [msys2_mingw_bin]

    git_cmd_dir = _find_git_cmd_dir()
    if git_cmd_dir:
        path_entries.append(git_cmd_dir)
    else:
        warn("Git was not found in a PATH-safe location")

    path_entries.extend(_path_entries_from_string(_env_get_ci(env, "PATH")))
    clean_path = os.pathsep.join(_dedupe_existing_path_entries(path_entries))
    _env_set_ci(env, "PATH", _filter_sh_from_path(clean_path))

    return env


def prepare_mingw_env(msys2_mingw_bin: Path) -> Dict[str, str]:
    """Prepare a clean environment for MinGW builds.

    Constructs a minimal PATH with only MSYS2 mingw64/bin and Windows
    system directories.  Filters sh.exe from PATH.
    """
    if not msys2_mingw_bin.is_dir():
        die(f"MSYS2 MinGW bin directory not found: {msys2_mingw_bin}")

    system_root = os.environ.get("SystemRoot", r"C:\Windows")
    system_dirs = [
        Path(system_root) / "System32",
        Path(system_root),
    ]

    path_entries: List[Path] = [msys2_mingw_bin]

    git_cmd_dir = _find_git_cmd_dir()
    if git_cmd_dir:
        path_entries.append(git_cmd_dir)
    else:
        warn("Git was not found in a PATH-safe location")

    path_entries.extend(system_dirs)
    clean_path = os.pathsep.join(_dedupe_existing_path_entries(path_entries))

    # Start from the current environment and replace PATH
    env = dict(os.environ)
    _env_set_ci(env, "PATH", _filter_sh_from_path(clean_path))

    return env


def verify_tools_in_env(env: Dict[str, str], required: Tuple[str, ...]) -> None:
    """Verify that all required tools are accessible in the given environment."""
    path = _env_get_ci(env, "PATH")
    missing: List[str] = []
    for tool in required:
        found = shutil.which(tool, path=path)
        if not found:
            missing.append(tool)
        else:
            log(f"  {tool} -> {found}")
    if missing:
        die(f"Required tools not found in PATH: {', '.join(missing)}")


def _toolchain_root_dirname(toolchain: str) -> str:
    if toolchain == "mingw":
        return TOOLCHAIN_ROOT_MINGW
    return TOOLCHAIN_ROOT_MSVC


# =============================================================================
# Make helpers (Qt5 only - Qt6 uses cmake --build)
# =============================================================================

def _make_build_cmd(make_cmd: str, jobs: int) -> List[str]:
    """Build the make command with appropriate parallelism flag."""
    name = Path(make_cmd).stem.lower()
    if name in ("mingw32-make", "jom"):
        return [make_cmd, f"-j{jobs}"]
    # nmake does not support -j
    return [make_cmd]


def _make_install_cmd(make_cmd: str) -> List[str]:
    return [make_cmd, "install"]


# =============================================================================
# Patch helpers
# =============================================================================

def _apply_windows_patches(src: Path, prefix: Path, qt_label: str, toolchain: str) -> None:
    """Apply common Windows patches, then optional toolchain-specific patches.

    Since Windows MinGW/MSVC builds now live under separate root directories
    (MinGW/ and MSVC/), the install prefix name no longer contains -mingw or
    -msvc.  Do not use prefix.name as a patch lookup key here, otherwise generic
    Unix patch sets such as qt-patches/Qt-5.15.18/ could be applied on Windows.

    Looks for patch directories in this order:
      1. qt-patches/Qt-{label}-Windows/   (common to both MinGW and MSVC)
      2. qt-patches/Qt-{label}-{toolchain}/ (optional, e.g. Qt-5.15.18-mingw)
    """
    common_name = f"{INSTALL_QT_PREFIX_DIRNAME}{qt_label}-Windows"
    toolchain_name = f"{INSTALL_QT_PREFIX_DIRNAME}{qt_label}-{toolchain}"
    apply_patches(src, prefix, patch_set_name=common_name)
    apply_patches(src, prefix, patch_set_name=toolchain_name)


# =============================================================================
# Build functions
# =============================================================================

def build_qt5_windows(
    src: Path,
    prefix: Path,
    build_dir: Path,
    qt_label: str,
    toolchain: str,
    env: Dict[str, str],
    clean_build_dir: bool,
) -> None:
    _apply_windows_patches(src, prefix, qt_label, toolchain)

    name = prefix.name
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)

    if toolchain == "mingw":
        configure_args = QT5_CONFIGURE_WINDOWS_MINGW_ARGS
    else:
        configure_args = QT5_CONFIGURE_WINDOWS_MSVC_ARGS

    make_cmd = find_windows_make(toolchain)

    cmd = [str(configure), "-prefix", str(prefix), *configure_args]
    log(f"Configuring Qt5 ({name})")
    run(cmd, cwd=build_dir, env=env)

    # After configure, qtbase/bin/ may contain bootstrap tools (qmake, moc, etc.)
    # needed by subsequent module builds.
    build_env = dict(env)
    qtbase_bin = build_dir / "qtbase" / "bin"
    if qtbase_bin.is_dir():
        build_env["PATH"] = f"{qtbase_bin}{os.pathsep}{build_env.get('PATH', '')}"

    log(f"Building Qt5 ({name})")
    run(_make_build_cmd(make_cmd, JOBS), cwd=build_dir, env=build_env)

    log(f"Installing Qt5 ({name})")
    run(_make_install_cmd(make_cmd), cwd=build_dir, env=build_env)

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


def build_qt6_windows(
    src: Path,
    prefix: Path,
    build_dir: Path,
    qt_label: str,
    toolchain: str,
    env: Dict[str, str],
    clean_build_dir: bool,
) -> None:
    _apply_windows_patches(src, prefix, qt_label, toolchain)

    name = prefix.name
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)

    cmd = [str(configure), "-prefix", str(prefix), *QT6_CONFIGURE_WINDOWS_ARGS]
    log(f"Configuring Qt6 ({name})")
    run(cmd, cwd=build_dir, env=env)

    log(f"Building Qt6 ({name})")
    run(["cmake", "--build", ".", "--parallel", str(JOBS)], cwd=build_dir, env=env)

    log(f"Installing Qt6 ({name})")
    run(["cmake", "--install", "."], cwd=build_dir, env=env)

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    if not is_windows():
        die("This script is intended for Windows only.")

    parser = argparse.ArgumentParser(
        prog="build-qt-windows.py",
        description="Build Qt 5.15/6.5/6.8 from KDE supermodule (Windows, MinGW or MSVC).",
    )
    parser.add_argument("repo_path", type=Path,
                        help="Full path to Qt supermodule repository.")
    parser.add_argument("--toolchain", required=True, choices=["mingw", "msvc"],
                        help="Compiler toolchain to use.")

    # Build selection
    parser.add_argument("--skip-qt515", action="store_true",
                        help="Skip Qt 5.15 build.")
    parser.add_argument("--skip-qt65", action="store_true",
                        help="Skip Qt 6.5 build.")
    parser.add_argument("--skip-qt68", action="store_true",
                        help="Skip Qt 6.8 build.")

    # MSYS2
    parser.add_argument("--msys2-path", type=Path, default=None,
                        help="Path to MSYS2 root (default: C:\\msys64). "
                             "The script uses <msys2>/mingw64/bin for tools.")

    # Cleanup
    parser.add_argument("--clean-build-dirs", action="store_true",
                        help="Remove build directories after successful installation.")

    args = parser.parse_args()

    toolchain: str = args.toolchain

    # Resolve MSYS2 path
    msys2_root = args.msys2_path or Path(r"C:\msys64")
    msys2_mingw_bin = msys2_root / "mingw64" / "bin"

    # Prepare environment
    log(f"Toolchain: {toolchain}")
    log(f"MSYS2 MinGW bin: {msys2_mingw_bin}")

    if toolchain == "msvc":
        env = prepare_msvc_env(msys2_mingw_bin)
        required_tools = REQUIRED_TOOLS_MSVC
    else:
        env = prepare_mingw_env(msys2_mingw_bin)
        required_tools = REQUIRED_TOOLS_MINGW

    log("Verifying tools:")
    verify_tools_in_env(env, required_tools)
    os.environ.update(env)

    repo_path = args.repo_path.resolve()
    ensure_super_repo(repo_path)

    sibling_root = repo_path.parent
    toolchain_root = sibling_root / _toolchain_root_dirname(toolchain)
    toolchain_root.mkdir(parents=True, exist_ok=True)
    log(f"Toolchain root: {toolchain_root}")

    # Worktrees
    wt515 = toolchain_root / WT_QT515_NAME
    wt65 = toolchain_root / WT_QT65_NAME
    wt68 = toolchain_root / WT_QT68_NAME

    # Install roots
    inst515 = toolchain_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    inst65 = toolchain_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    inst68 = toolchain_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT68_LABEL}"

    # Build roots
    bld515 = wt515 / f"{BUILD_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    bld65 = wt65 / f"{BUILD_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    bld68 = wt68 / f"{BUILD_QT_PREFIX_DIRNAME}{QT68_LABEL}"

    # Create worktrees / init-repository
    if not args.skip_qt515:
        ensure_worktree(repo_path, wt515, QT515_SUPER_SHA)
        reset_all_submodules(wt515)
        log("Initializing Qt 5.15 submodules")
        run_init_repository(wt515, QT5_WINDOWS_MODULES_LIST)

    if not args.skip_qt65:
        ensure_worktree(repo_path, wt65, QT65_SUPER_SHA)
        reset_all_submodules(wt65)
        log("Initializing Qt 6.5 submodules")
        run_init_repository(wt65, QT6_WINDOWS_MODULES_LIST)

    if not args.skip_qt68:
        ensure_worktree(repo_path, wt68, QT68_SUPER_SHA)
        reset_all_submodules(wt68)
        log("Initializing Qt 6.8 submodules")
        run_init_repository(wt68, QT6_WINDOWS_MODULES_LIST)

    # --- Qt 5.15 --------------------------------------------------------------
    if not args.skip_qt515:
        build_qt5_windows(
            src=wt515,
            prefix=inst515,
            build_dir=bld515,
            qt_label=QT515_LABEL,
            toolchain=toolchain,
            env=env,
            clean_build_dir=args.clean_build_dirs,
        )

    # --- Qt 6.5 ---------------------------------------------------------------
    if not args.skip_qt65:
        build_qt6_windows(
            src=wt65,
            prefix=inst65,
            build_dir=bld65,
            qt_label=QT65_LABEL,
            toolchain=toolchain,
            env=env,
            clean_build_dir=args.clean_build_dirs,
        )

    # --- Qt 6.8 ---------------------------------------------------------------
    if not args.skip_qt68:
        build_qt6_windows(
            src=wt68,
            prefix=inst68,
            build_dir=bld68,
            qt_label=QT68_LABEL,
            toolchain=toolchain,
            env=env,
            clean_build_dir=args.clean_build_dirs,
        )

    log("Done.")


if __name__ == "__main__":
    main()

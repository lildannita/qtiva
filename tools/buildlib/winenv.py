"""Windows build environment for the Qt build script (MinGW or MSVC).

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

import os
import shutil
import subprocess
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple

from buildlib.log import log, warn, die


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


def toolchain_root_dirname(toolchain: str) -> str:
    if toolchain == "mingw":
        return TOOLCHAIN_ROOT_MINGW
    return TOOLCHAIN_ROOT_MSVC

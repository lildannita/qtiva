"""Platform detection and basic tool helpers."""

from __future__ import annotations

import os
import platform as _platform
import sys
from typing import Optional, Tuple

from buildlib.log import die


JOBS = os.cpu_count() or 1


def is_linux() -> bool:
    return sys.platform.startswith("linux")


def is_macos() -> bool:
    return sys.platform == "darwin"


def which(cmd: str) -> Optional[str]:
    from shutil import which as _which
    return _which(cmd)


def find_make() -> str:
    for candidate in ("make", "gmake"):
        p = which(candidate)
        if p:
            return p
    die("Neither make nor gmake found in PATH.")
    return "make"

def find_generator() -> Optional[str]:
    if which("ninja"):
        return "Ninja"
    if _platform.system() != "Windows":
        return "Unix Makefiles"
    return None  # let CMake choose on Windows


def check_required_tools(tools: Tuple[str, ...]) -> None:
    """Die if any of the listed tools is missing from PATH."""
    for tool in tools:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

def detect_host() -> Tuple[str, str]:
    system = _platform.system().lower()
    machine = _platform.machine().lower()

    platform_map = {
        "linux": "linux",
        "darwin": "macos",
        "windows": "windows",
    }
    arch_map = {
        "x86_64": "x86_64",
        "amd64": "x86_64",
        "aarch64": "aarch64",
        "arm64": "arm64",
    }

    host_platform = platform_map.get(system, system)
    host_arch = arch_map.get(machine, machine)
    return host_platform, host_arch

"""Platform detection and basic tool helpers."""

from __future__ import annotations

import os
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


def check_required_tools(tools: Tuple[str, ...]) -> None:
    """Die if any of the listed tools is missing from PATH."""
    for tool in tools:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

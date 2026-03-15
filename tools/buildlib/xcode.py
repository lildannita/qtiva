"""macOS Xcode developer directory management."""

from __future__ import annotations

import subprocess
from typing import Final, Optional

from buildlib.log import log, die
from buildlib.platform import is_macos


XCODE_FULL_DEVELOPER_DIR: Final[str] = "/Applications/Xcode.app/Contents/Developer"
XCODE_CLT_DEVELOPER_DIR: Final[str] = "/Library/Developer/CommandLineTools"


def xcode_get_current_developer_dir() -> Optional[str]:
    if not is_macos():
        return None
    try:
        p = subprocess.run(
            ["xcode-select", "-p"],
            capture_output=True, text=True, check=True,
        )
        return p.stdout.strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        return None


def xcode_is_full_xcode(developer_dir: Optional[str]) -> bool:
    if developer_dir is None:
        return False
    # Full Xcode: /Applications/Xcode.app/Contents/Developer (or similar .app path)
    return developer_dir.endswith("/Contents/Developer") and "/Xcode" in developer_dir


def xcode_full_xcode_exists() -> bool:
    from pathlib import Path
    return Path(XCODE_FULL_DEVELOPER_DIR).is_dir()


def xcode_switch_to(developer_dir: str) -> None:
    log(f"Switching Xcode developer directory to: {developer_dir}")
    try:
        subprocess.run(
            ["sudo", "xcode-select", "--switch", developer_dir],
            check=True,
        )
    except subprocess.CalledProcessError as e:
        die(
            f"Failed to switch Xcode developer directory to {developer_dir} "
            f"(exit={e.returncode}).  Make sure you have sudo privileges."
        )


def xcode_restore(original_dir: Optional[str]) -> None:
    if not is_macos() or original_dir is None:
        return

    current = xcode_get_current_developer_dir()
    if current == original_dir:
        return  # nothing to restore

    log(f"Restoring original Xcode developer directory: {original_dir}")
    xcode_switch_to(original_dir)

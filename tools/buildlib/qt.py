"""Qt installation discovery."""

from __future__ import annotations

import re
from pathlib import Path
from typing import Dict, Final, Optional

from buildlib.log import log, die


QT_INSTALL_RE: Final = re.compile(
    r"^Qt-(\d+\.\d+\.\d+)(-Android(?:-([a-zA-Z0-9_-]+))?)?$"
)


def find_qt_installations(
    qt_installs_dir: Path,
) -> Dict[str, Dict[str, Path]]:
    """Discover Qt installations.

    Returns dict: {version: {"desktop": Path, "android": Path, "android-arm64-v8a": Path, ...}}

    For Qt5:  "android" key - single install for all ABIs
    For Qt6:  "android-{abi}" keys - one install per ABI
    """
    result: Dict[str, Dict[str, Path]] = {}

    if not qt_installs_dir.is_dir():
        die(f"Qt installations directory does not exist: {qt_installs_dir}")

    for entry in sorted(qt_installs_dir.iterdir()):
        if not entry.is_dir():
            continue
        m = QT_INSTALL_RE.match(entry.name)
        if not m:
            continue
        version = m.group(1)
        is_android = m.group(2) is not None
        abi = m.group(3)  # None for Qt5-style "Qt-5.15.18-Android", str for Qt6

        if version not in result:
            result[version] = {}

        if not is_android:
            key = "desktop"
        elif abi:
            # Qt6: "android-arm64-v8a" / "android-x86_64"
            key = f"android-{abi}"
        else:
            # Qt5: "android" (all ABIs in one)
            key = "android"

        result[version][key] = entry
        log(f"Found Qt {version} ({key}): {entry}")

    return result


def qt_major_from_version(version: str) -> int:
    return int(version.split(".")[0])

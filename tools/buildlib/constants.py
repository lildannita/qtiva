from __future__ import annotations

from pathlib import Path
from typing import Final, Tuple

REPO_ROOT: Final[Path] = Path(__file__).resolve().parents[2]

REQUIRED_TOOLS: Final[Tuple[str, ...]] = ("cmake",)

ANDROID_ABIS: Final[Tuple[str, ...]] = ("arm64-v8a", "x86_64")
ANDROID_NATIVE_API_LEVEL: Final[str] = "24"
ANDROID_NDK_VERSION: Final[str] = "25.2.9519653"

QT6_VERSION_MAJOR: Final[int] = 6
QT5_VERSION_MAJOR: Final[int] = 5
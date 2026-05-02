"""Common helpers for building CMake projects against multiple Qt versions and platforms."""

from __future__ import annotations

from pathlib import Path
from typing import Dict, List, Optional

from buildlib.constants import (QT5_VERSION_MAJOR, QT6_VERSION_MAJOR)
from buildlib.log import die
from buildlib.platform import is_windows
from buildlib.process import run


def qt_cmake_dir(qt_install: Path, qt_major: int) -> Path:
    if qt_major != QT6_VERSION_MAJOR and qt_major != QT5_VERSION_MAJOR:
        die(f"Unknown Qt major version: {qt_major}")
        return # unreachable

    qt_cmake_dir = qt_install / "lib" / "cmake" / f"Qt{qt_major}"

    qt_cmake_candidates = (
        qt_cmake_dir / f"qt{qt_major}-config.cmake",
        qt_cmake_dir / f"Qt{qt_major}Config.cmake"
    )
    if not any(p.is_file() for p in qt_cmake_candidates):
        die(f"Qt CMake config not found in {qt_cmake_dir}")
        return # unreachable

    return qt_cmake_dir


def qt_cmake_arg(qt_install: Path, qt_major: int) -> str:
    qt_cmake_dir_path = str(qt_cmake_dir(qt_install, qt_major))
    return f"-DQt{qt_major}_DIR={qt_cmake_dir_path}"


def cmake_configure(
    source_dir: Path,
    build_dir: Path,
    extra_args: List[str],
    qt6_install: Optional[Path],
    generator: Optional[str] = None,
    env: Optional[Dict[str, str]] = None,
) -> None:
    cmake = "cmake"
    if qt6_install:
        if is_windows():
            qt_cmake = qt6_install / "bin" / "qt-cmake.bat"
        else:
            qt_cmake = qt6_install / "bin" / "qt-cmake"
        if not qt_cmake.is_file():
            die(f"qt-cmake not found: {qt_cmake}")
            return None  # unreachable
        cmake = str(qt_cmake)

    cmd = [cmake, "-S", str(source_dir), "-B", str(build_dir)]
    if generator:
        cmd += ["-G", generator]
    cmd += extra_args
    run(cmd, env=env)


def cmake_build(build_dir: Path, env: Optional[Dict[str, str]] = None) -> None:
    # Use a single job to avoid parallel Android packaging/Gradle conflicts
    run(["cmake", "--build", str(build_dir), "--parallel", "1"], env=env)

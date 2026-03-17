"""Common helpers for building CMake projects against multiple Qt versions and platforms."""

from __future__ import annotations

from pathlib import Path
from typing import Dict, List, Optional

from buildlib.log import die
from buildlib.process import run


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
        qt_cmake = qt6_install / "bin" / "qt-cmake"
        if not qt_cmake.is_file():
            die(f"qt-cmake (Qt6) not found: {qt_cmake}")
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

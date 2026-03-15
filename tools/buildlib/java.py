"""Java / JDK discovery helpers."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path
from typing import Dict, Final, Optional, Tuple

from buildlib.log import log, die
from buildlib.platform import is_linux, is_macos


# --- Java version requirements ------------------------------------------------
JAVA_VERSION_QT5: Final[int] = 11
JAVA_VERSION_QT6: Final[int] = 17
JAVA_VERSION_FOR_APPS: Final[int] = 17

# --- Well-known JAVA_HOME locations -------------------------------------------
# Homebrew on macOS
MACOS_JDK_PATHS: Final[Dict[int, Tuple[str, ...]]] = {
    11: (
        "/opt/homebrew/opt/openjdk@11/libexec/openjdk.jdk/Contents/Home",  # ARM
        "/usr/local/opt/openjdk@11/libexec/openjdk.jdk/Contents/Home",    # Intel
    ),
    17: (
        "/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home",
        "/usr/local/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home",
    ),
}
# Typical Linux locations
LINUX_JDK_PATHS: Final[Dict[int, Tuple[str, ...]]] = {
    11: (
        "/usr/lib/jvm/java-11-openjdk-amd64",
        "/usr/lib/jvm/java-11-openjdk",
        "/usr/lib/jvm/java-11",
    ),
    17: (
        "/usr/lib/jvm/java-17-openjdk-amd64",
        "/usr/lib/jvm/java-17-openjdk",
        "/usr/lib/jvm/java-17",
    ),
}


def find_java_home(version: int, cli_value: Optional[Path] = None) -> Path:
    """Find JAVA_HOME for a given major version.

    Priority:
      1. CLI --java-home-11 / --java-home-17
      2. macOS: /usr/libexec/java_home -v <version> (if available)
      3. Well-known Homebrew / Linux paths
      4. Existing JAVA_HOME env variable (if it matches the required version)
    """
    # 1. Explicit CLI
    if cli_value is not None:
        p = cli_value.resolve()
        if not (p / "bin" / "java").exists():
            die(f"--java-home-{version} points to {p} but bin/java not found there.")
        return p

    # 2. macOS java_home helper
    if is_macos():
        try:
            out = subprocess.run(
                ["/usr/libexec/java_home", "-v", str(version)],
                capture_output=True, text=True, check=True,
            )
            p = Path(out.stdout.strip())
            if p.exists() and (p / "bin" / "java").exists():
                log(f"java_home utility found JDK {version}: {p}")
                return p
        except (subprocess.CalledProcessError, FileNotFoundError):
            pass

    # 3. Well-known paths
    candidates: Tuple[str, ...] = ()
    if is_macos():
        candidates = MACOS_JDK_PATHS.get(version, ())
    elif is_linux():
        candidates = LINUX_JDK_PATHS.get(version, ())

    for c in candidates:
        p = Path(c)
        if p.exists() and (p / "bin" / "java").exists():
            log(f"Found JDK {version} at well-known path: {p}")
            return p

    # 4. Fallback: current JAVA_HOME if it has the right version
    current = os.environ.get("JAVA_HOME", "").strip()
    if current:
        p = Path(current).resolve()
        java_bin = p / "bin" / "java"
        if java_bin.exists():
            try:
                out = subprocess.run(
                    [str(java_bin), "-version"],
                    capture_output=True, text=True, check=True,
                )
                ver_line = out.stderr.splitlines()[0] if out.stderr else ""
                if f'"{version}.' in ver_line or f'"{version}"' in ver_line:
                    log(f"Existing JAVA_HOME matches version {version}: {p}")
                    return p
            except (subprocess.CalledProcessError, FileNotFoundError, IndexError):
                pass

    die(
        f"Could not find Java (OpenJDK) {version}. "
        f"Install it and set --java-home-{version} or ensure it is discoverable."
    )
    return Path()

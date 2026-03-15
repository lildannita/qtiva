"""Subprocess wrappers with logging."""

from __future__ import annotations

import shlex
import subprocess
from pathlib import Path
from typing import Dict, List, Optional

from buildlib.log import log, die


def run(
    cmd: List[str],
    cwd: Optional[Path] = None,
    env: Optional[Dict[str, str]] = None,
    check: bool = True,
) -> subprocess.CompletedProcess:
    cmd_str = shlex.join(cmd)
    log(f"$ {cmd_str}")
    try:
        return subprocess.run(cmd, cwd=str(cwd) if cwd else None, env=env, check=check, text=True)
    except subprocess.CalledProcessError as e:
        die(f"Command failed (exit={e.returncode}): {cmd_str}")
    except FileNotFoundError:
        die(f"Executable not found: {cmd[0]}")


def capture(
    cmd: List[str],
    cwd: Optional[Path] = None,
    env: Optional[Dict[str, str]] = None,
    check: bool = True,
) -> str:
    cmd_str = shlex.join(cmd)
    log(f"$ {cmd_str}")
    try:
        p = subprocess.run(
            cmd,
            cwd=str(cwd) if cwd else None,
            env=env,
            check=check,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        return p.stdout
    except subprocess.CalledProcessError as e:
        die(f"Command failed: {cmd_str}\n{e.stderr.strip()}")
    except FileNotFoundError:
        die(f"Executable not found: {cmd[0]}")

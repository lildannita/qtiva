"""Subprocess wrappers with logging."""

from __future__ import annotations

import shlex
import sys
import subprocess
from pathlib import Path
from typing import Dict, List, Optional

from buildlib.log import log, die


_quiet: bool = False
_dry_run: bool = False


def set_quiet(quiet: bool) -> None:
    global _quiet
    _quiet = quiet


def set_dry_run(dry_run: bool) -> None:
    """In dry-run mode `run()` only logs commands; `capture()` still executes
    (it is used for read-only queries such as `git rev-parse`)."""
    global _dry_run
    _dry_run = dry_run


def is_dry_run() -> bool:
    return _dry_run


def run(
    cmd: List[str],
    cwd: Optional[Path] = None,
    env: Optional[Dict[str, str]] = None,
    check: bool = True,
) -> subprocess.CompletedProcess:
    cmd_str = shlex.join(cmd)
    log(f"$ {cmd_str}")
    if _dry_run:
        return subprocess.CompletedProcess(cmd, 0)
    try:
        if _quiet:
            proc = subprocess.run(
                cmd,
                cwd=str(cwd) if cwd else None,
                env=env,
                check=False,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
            )

            if check and proc.returncode != 0:
                if proc.stdout:
                    sys.stderr.write(proc.stdout)
                    if not proc.stdout.endswith("\n"):
                        sys.stderr.write("\n")
                die(f"Command failed (exit={proc.returncode}): {cmd_str}")

            return proc

        return subprocess.run(
            cmd,
            cwd=str(cwd) if cwd else None,
            env=env,
            check=check,
            text=True,
        )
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

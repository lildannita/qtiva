"""Logging helpers with a configurable tag."""

from __future__ import annotations

import sys


_tag: str = "buildlib"


def set_tag(tag: str) -> None:
    """Set the tag that appears in log/warn/die prefixes."""
    global _tag
    _tag = tag


def info(msg: str) -> None:
    print(msg, file=sys.stderr)


def log(msg: str) -> None:
    info(f"[LOG ({_tag})] {msg}")


def warn(msg: str) -> None:
    info(f"[WARN ({_tag})] {msg}")


def die(msg: str, code: int = 1) -> None:
    info(f"[ERROR ({_tag})] {msg}")
    raise SystemExit(code)

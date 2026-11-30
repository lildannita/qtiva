#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Find Qt installations and resolve agent / test app build targets.

Run by CMake at configure time. Prints the table of found installations and
writes the targets to a JSON file. build-agents.py and build-test-apps.py take
that file with --qt-installs-file, so the printed table is what gets built.
Discovery rules: buildlib/qt.py.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.log import set_tag, log
from buildlib.platform import detect_host
from buildlib.qt import (
    add_qt_search_args,
    default_host_qt,
    disabled_kinds,
    log_qt_targets,
    parse_android_abis,
    resolve_qt_targets,
    save_qt_targets,
)

set_tag("find-qt")


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="find-qt.py",
        description="Find Qt installations and write qtiva build targets.",
    )
    add_qt_search_args(parser)
    parser.add_argument(
        "--host-min-version",
        default=None,
        help="Minimal Qt version for the daemon; picks the default daemon Qt.",
    )
    parser.add_argument("--output", type=Path, required=True, help="JSON file to write.")
    args = parser.parse_args()

    host_platform, host_arch = detect_host()
    targets = resolve_qt_targets(
        search_dirs=args.qt_search_dir,
        qt_dirs=args.qt_dir,
        host_platform=host_platform,
        host_arch=host_arch,
        android_abis=parse_android_abis(args.android_abis),
        disabled_kinds=disabled_kinds(args),
    )
    log_qt_targets(targets)

    host = default_host_qt(targets, args.host_min_version) if args.host_min_version else None
    if args.host_min_version:
        log(f"Default daemon Qt (highest desktop Qt >= {args.host_min_version}): "
            f"{host.path if host else 'none'}")

    save_qt_targets(args.output.resolve(), targets, host.path if host else None)


if __name__ == "__main__":
    main()

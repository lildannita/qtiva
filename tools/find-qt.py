#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Find Qt installations, resolve agent / test app build targets and choose the daemon Qt.

Run by CMake at configure time. Prints the table of found installations and
writes the targets and the daemon Qt to a JSON file. build-agents.py and build-test-apps.py take
that file with --qt-installs-file, so the printed table is what gets built.
Discovery rules: buildlib/qt.py.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.log import set_tag, log, die
from buildlib.platform import detect_host
from buildlib.qt import (
    add_qt_search_args,
    disabled_kinds,
    given_daemon_qt,
    highest_daemon_qt,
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
        "--daemon-min-versions",
        nargs="+",
        required=True,
        help="Minimal Qt versions for the daemon, one per Qt major.",
    )
    parser.add_argument("--project-qt", default="", help="Qt loaded by the embedding project.")
    parser.add_argument("--daemon-qt-dir", default="", help="Qt installation for the daemon.")
    parser.add_argument("--qmake", default="", help="qmake of the Qt Creator kit.")
    parser.add_argument(
        "--prefix-path",
        type=Path,
        action="append",
        default=[],
        help="Entry of CMAKE_PREFIX_PATH (repeatable); the first one with Qt counts.",
    )
    parser.add_argument("--output", type=Path, required=True, help="JSON file to write.")
    args = parser.parse_args()

    host_platform, host_arch = detect_host()
    daemon = given_daemon_qt(
        project_qt=args.project_qt,
        daemon_qt_dir=args.daemon_qt_dir,
        qmake=args.qmake,
        prefix_paths=args.prefix_path,
        host_platform=host_platform,
        min_versions=args.daemon_min_versions,
    )
    if daemon is None and not args.qt_dir:
        die("No Qt given: set QTIVA_DAEMON_QT_DIR, QTIVA_AGENT_QT_DIRS or a Qt in "
            "CMAKE_PREFIX_PATH.")

    targets = resolve_qt_targets(
        qt_dirs=args.qt_dir or [daemon.cmake_dir],
        host_platform=host_platform,
        host_arch=host_arch,
        android_abis=parse_android_abis(args.android_abis),
        disabled_kinds=disabled_kinds(args),
    )
    log_qt_targets(targets)

    daemon = daemon or highest_daemon_qt(targets, args.daemon_min_versions)
    log(f"Daemon Qt {daemon.version}: {daemon.cmake_dir} ({daemon.source})")

    save_qt_targets(args.output.resolve(), targets, daemon)


if __name__ == "__main__":
    main()

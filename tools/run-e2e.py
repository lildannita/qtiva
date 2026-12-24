#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Play the end-to-end scenarios of tests/e2e against one qtiva build.

Scenarios and their conditions come from tests/e2e/manifest.toml, how to launch the
apps from tests/e2e/qtiva.yml. qtiva is started once per scenario and Qt version, so
every scenario has its own result and timeout. Full Qt versions come from
qtiva_qt_installs.json of the build: the manifest names Qt by major.minor.

Output: one line per run, a table "scenario x Qt version" and the number of runs by
status. The output of every run goes to <build>/e2e.log, overwritten each time. Exit
code 0 only if nothing failed.
"""

from __future__ import annotations

import argparse
import fnmatch
import json
import os
import subprocess
import sys
import time
import tomllib
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, TextIO

# Make `buildlib` importable.
sys.path.insert(0, str(Path(__file__).resolve().parent))

from buildlib.android import resolve_android_sdk
from buildlib.constants import REPO_ROOT
from buildlib.log import set_tag, info, die
from buildlib.platform import detect_host

set_tag("run-e2e")

E2E_DIR = REPO_ROOT / "tests" / "e2e"
CONFIG = E2E_DIR / "qtiva.yml"
MANIFEST = E2E_DIR / "manifest.toml"
PLATFORMS = ("linux", "macos", "windows", "android")

PASSED = "passed"
FAILED = "FAILED"
SKIPPED = "skipped"


@dataclass
class Test:
    script: str
    platforms: List[str]
    qt: List[str]
    fixed_qt: bool
    fails_with: str
    reason: str


@dataclass
class Result:
    status: str
    note: str = ""


@dataclass
class Target:
    platform: str
    arch: str
    # major.minor -> (full version, Qt installation)
    qt: Dict[str, tuple] = field(default_factory=dict)


# =============================================================================
# Inputs
# =============================================================================

def load_manifest() -> tuple:
    with MANIFEST.open("rb") as f:
        data = tomllib.load(f)
    versions = data.get("qt", [])
    if not versions:
        die(f"{MANIFEST}: no \"qt\" versions")
    tests = []
    for raw in data.get("tests", []):
        script = raw.get("script")
        if not script:
            die(f"{MANIFEST}: a test without \"script\"")
        unknown = set(raw) - {"script", "platforms", "qt", "fixed_qt", "fails_with", "reason"}
        if unknown:
            die(f"{MANIFEST}: {script}: unknown fields {sorted(unknown)}")
        platforms = raw.get("platforms", list(PLATFORMS))
        for p in platforms:
            if p not in PLATFORMS:
                die(f"{MANIFEST}: {script}: unknown platform {p}")
        qt = raw.get("qt", versions)
        for v in qt:
            if v not in versions:
                die(f"{MANIFEST}: {script}: Qt {v} is not in \"qt\"")
        tests.append(Test(script, platforms, qt, raw.get("fixed_qt", False),
                          raw.get("fails_with", ""), raw.get("reason", "")))
    return versions, tests


def resolve_target(build_dir: Path, platform: str, arch: str, versions: List[str]) -> Target:
    installs_file = build_dir / "qtiva_qt_installs.json"
    if not installs_file.is_file():
        die(f"{installs_file} not found: is {build_dir} a configured qtiva build?")
    targets = json.loads(installs_file.read_text())["targets"]
    result = Target(platform, arch)
    for major_minor in versions:
        for t in targets:
            if (t["skip"] == "" and t["platform"] == platform and t["arch"] == arch
                    and t["version"].startswith(major_minor + ".")):
                result.qt[major_minor] = (t["version"], Path(t["path"]))
                break
    return result


def android_abi(device: str) -> str:
    adb = resolve_android_sdk(None) / "platform-tools" / "adb"
    cmd = [str(adb)] + (["-s", device] if device else []) + ["shell", "getprop", "ro.product.cpu.abi"]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    abi = proc.stdout.strip()
    if proc.returncode != 0 or not abi:
        die(f"Cannot get the device ABI ({' '.join(cmd)}): {proc.stderr.strip()}")
    return abi


# =============================================================================
# Runs
# =============================================================================

def run_env(args: argparse.Namespace, target: Target, full_qt: str, qt_path: Path,
            script: str) -> Dict[str, str]:
    android = target.platform == "android"
    env = dict(os.environ)
    env.update({
        "E2E_SCRIPT": f"scripts/{script}",
        "E2E_APPS": str(args.build_dir / "test_apps"),
        "E2E_QT": full_qt,
        "E2E_PLATFORM": target.platform,
        "E2E_ANDROID_QT_LIBS": str(qt_path / "lib") if android else "",
        "E2E_ANDROID_ABI": target.arch if android else "",
        "E2E_ANDROID_DEVICE": args.device if android else "",
        "QTIVA_PACKS_DIR": str(args.build_dir / "packs"),
    })
    # Apps with a fixed Qt version: E2E_QT_515, E2E_QT_65, ...
    for major_minor, (version, _) in target.qt.items():
        env["E2E_QT_" + major_minor.replace(".", "")] = version
    return env


def check_run(test: Test, returncode: int, log_path: Path, output_start: int) -> Result:
    if not test.fails_with:
        return Result(PASSED) if returncode == 0 else Result(FAILED, f"exit code {returncode}")
    if returncode == 0:
        return Result(FAILED, "passed, but had to fail")
    # 1 is a failed script, anything else is a problem of qtiva itself
    if returncode != 1:
        return Result(FAILED, f"exit code {returncode}")
    with log_path.open("rb") as log:
        log.seek(output_start)
        output = log.read().decode("utf-8", errors="replace")
    if test.fails_with not in output:
        return Result(FAILED, f"failed without \"{test.fails_with}\"")
    return Result(PASSED)


def play(args: argparse.Namespace, target: Target, full_qt: str, qt_path: Path, test: Test,
         log_file: TextIO) -> Result:
    script = test.script
    if not (E2E_DIR / "scripts" / script).is_file():
        return Result(FAILED, "no such script")

    mode = "--playback-android" if target.platform == "android" else "--playback"
    if args.slow:
        mode += "-slow"
    cmd = [str(args.qtiva), str(CONFIG), mode]
    title = f"{target.platform} qt-{full_qt} {script}"
    log_file.write(f"\n=== {title} ===\n$ {' '.join(cmd)}\n")
    log_file.flush()
    info(f"[{target.platform} qt-{full_qt}] {script} ...")

    output_start = Path(log_file.name).stat().st_size
    started = time.monotonic()
    try:
        proc = subprocess.run(cmd, env=run_env(args, target, full_qt, qt_path, script),
                              stdout=log_file, stderr=subprocess.STDOUT, timeout=args.timeout)
        result = check_run(test, proc.returncode, Path(log_file.name), output_start)
    except subprocess.TimeoutExpired:
        result = Result(FAILED, f"timeout {args.timeout} s")
    elapsed = time.monotonic() - started

    log_file.write(f"=== {title}: {result.status} {result.note}\n")
    info(f"[{target.platform} qt-{full_qt}] {script} {result.status} {elapsed:.1f}s {result.note}")
    return result


def run_all(args: argparse.Namespace, target: Target, versions: List[str], tests: List[Test],
            log_file: TextIO) -> Dict[str, Dict[str, Result]]:
    """script -> column (major.minor or "fixed") -> result"""
    results: Dict[str, Dict[str, Result]] = {}
    for test in tests:
        row = results.setdefault(test.script, {})
        if target.platform not in test.platforms:
            row["all"] = Result(SKIPPED, test.reason or f"not on {target.platform}")
            continue
        if test.fixed_qt:
            # The apps name their Qt; E2E_QT is still needed by the config, take the newest
            newest = versions[-1]
            if newest not in target.qt:
                row["fixed"] = Result(SKIPPED, f"the build has no Qt {newest}")
                continue
            full_qt, qt_path = target.qt[newest]
            row["fixed"] = play(args, target, full_qt, qt_path, test, log_file)
            continue
        for major_minor in versions:
            if major_minor not in test.qt:
                row[major_minor] = Result(SKIPPED, test.reason or f"not on Qt {major_minor}")
            elif major_minor not in target.qt:
                row[major_minor] = Result(SKIPPED, f"the build has no Qt {major_minor}")
            else:
                full_qt, qt_path = target.qt[major_minor]
                row[major_minor] = play(args, target, full_qt, qt_path, test, log_file)
    return results


# =============================================================================
# Report
# =============================================================================

def report(target: Target, versions: List[str], results: Dict[str, Dict[str, Result]]) -> None:
    columns = [target.qt[v][0] if v in target.qt else v for v in versions]
    width = max([len("scenario")] + [len(s) for s in results])
    info(f"\nPlatform: {target.platform}-{target.arch}")
    info("  ".join(["scenario".ljust(width)] + [c.ljust(8) for c in columns]))

    notes: List[str] = []
    for script, row in results.items():
        if "all" in row or "fixed" in row:
            result = row.get("all") or row["fixed"]
            cells = [result.status.ljust(8)] * len(versions)
            if result.note:
                notes.append(f"{script}: {result.status} ({result.note})")
        else:
            cells = []
            for v in versions:
                result = row[v]
                cells.append(result.status.ljust(8))
                if result.note:
                    notes.append(f"{script} Qt {v}: {result.status} ({result.note})")
        info("  ".join([script.ljust(width)] + cells))

    if notes:
        info("")
        for note in notes:
            info(note)


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(prog="run-e2e.py", description=__doc__.strip().splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=os.environ.get("QTIVA_BUILD_DIR"),
                        help="qtiva build to test (default: $QTIVA_BUILD_DIR)")
    parser.add_argument("--platform", choices=PLATFORMS,
                        help="platform of the apps (default: the host)")
    parser.add_argument("--qt", action="append", metavar="MAJOR.MINOR",
                        help="only these Qt versions (repeatable)")
    parser.add_argument("--filter", action="append", metavar="GLOB",
                        help="only scenarios matching this glob, e.g. 'widgets/*' (repeatable)")
    parser.add_argument("--device", default="",
                        help="Android: adb serial (default: the only connected device)")
    parser.add_argument("--timeout", type=int, default=300,
                        help="seconds per scenario (default: 300)")
    parser.add_argument("--slow", action="store_true",
                        help="an action a second, to watch the run")
    args = parser.parse_args()

    if args.build_dir is None:
        die("No build: pass --build-dir or set QTIVA_BUILD_DIR")
    args.build_dir = Path(args.build_dir).resolve()
    host_platform, host_arch = detect_host()
    args.qtiva = args.build_dir / "bin" / ("qtiva.exe" if host_platform == "windows" else "qtiva")
    if not args.qtiva.is_file():
        die(f"{args.qtiva} not found: build qtiva first")

    versions, tests = load_manifest()
    if args.qt:
        for v in args.qt:
            if v not in versions:
                die(f"Qt {v} is not in {MANIFEST.name} (it has {', '.join(versions)})")
        versions = [v for v in versions if v in args.qt]
    if args.filter:
        tests = [t for t in tests if any(fnmatch.fnmatch(t.script, g) for g in args.filter)]
    if not tests:
        die("No scenarios to run")

    platform = args.platform or host_platform
    if platform == "android":
        arch = android_abi(args.device)
    elif platform == host_platform:
        arch = host_arch
    else:
        die(f"Cannot run {platform} apps on a {host_platform} host")
    target = resolve_target(args.build_dir, platform, arch, versions)

    log_path = args.build_dir / "e2e.log"
    with log_path.open("w") as log_file:
        results = run_all(args, target, versions, tests, log_file)
    report(target, versions, results)
    info(f"\nLog: {log_path}")
    counts = Counter(result.status for row in results.values() for result in row.values())
    info(f"Runs: {counts[PASSED] + counts[FAILED]}, passed: {counts[PASSED]}, "
         f"failed: {counts[FAILED]}, skipped: {counts[SKIPPED]}")
    raise SystemExit(1 if counts[FAILED] else 0)


if __name__ == "__main__":
    main()

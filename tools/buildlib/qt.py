"""Qt installation discovery.

Installations are recognised by their contents, never by directory names:
  - marker: lib/cmake/Qt{5,6}/Qt{5,6}Config.cmake;
  - version: PACKAGE_VERSION in Qt{5,6}ConfigVersion[Impl].cmake;
  - target platform: the target mkspec, QT_QMAKE_TARGET_MKSPEC in
    lib/cmake/Qt6/qt.toolchain.cmake (Qt 6) or the mkspecs dir in
    lib/cmake/Qt5Core/Qt5CoreConfigExtrasMkspecDir.cmake (Qt 5);
  - Android ABIs: DEFAULT_ANDROID_ABIS in mkspecs/qdevice.pri
    (one ABI per Qt 6 installation, possibly several per Qt 5 installation);
  - desktop target architectures: QT_ARCHS / QT_ARCH in mkspecs/qconfig.pri.

Every installation yields one build target per architecture or ABI. A target has
a kind: "desktop" (the host platform) or "android"; installations for any other
platform are listed but not built. Targets that produce the same pack compete:
explicitly listed installations win over searched ones, then the highest patch
version wins.
"""

from __future__ import annotations

import argparse
import json
import os
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Collection, Dict, Final, List, Optional, Sequence, Set, Tuple

from buildlib.constants import ANDROID_ABIS, QT5_VERSION_MAJOR, QT6_VERSION_MAJOR
from buildlib.log import info, log, warn, die
from buildlib.process import capture


KIND_DESKTOP: Final[str] = "desktop"
KIND_ANDROID: Final[str] = "android"
KINDS: Final[Tuple[str, ...]] = (KIND_DESKTOP, KIND_ANDROID)

PLATFORM_ANDROID: Final[str] = "android"

# Target mkspec prefix -> platform. "macx-ios" must come before "macx-".
_MKSPEC_PLATFORMS: Final[Tuple[Tuple[str, str], ...]] = (
    ("android-", PLATFORM_ANDROID),
    ("macx-ios", "ios"),
    ("macx-", "macos"),
    ("linux-", "linux"),
    ("win32-", "windows"),
)

QT_SEARCH_MAX_DEPTH: Final[int] = 3

# Qt build trees contain CMake configs too, so they must not be taken for installations.
BUILD_TREE_MARKERS: Final[Tuple[str, ...]] = ("CMakeCache.txt", ".qmake.stash", ".qmake.super")

# Python's platform.machine() and Qt's QT_ARCH spell some architectures differently.
_ARCH_ALIASES: Final[Dict[str, str]] = {"aarch64": "arm64", "amd64": "x86_64"}

_VERSION_RE: Final = re.compile(r'set\(PACKAGE_VERSION\s+"?(\d+\.\d+\.\d+)"?\s*\)')
_QT6_MKSPEC_RE: Final = re.compile(r"set\(QT_QMAKE_TARGET_MKSPEC\s+([^\s)]+)")
_QT5_MKSPEC_RE: Final = re.compile(r'/mkspecs/([^"\s)]+)')
_PRI_ASSIGN_RE: Final = re.compile(r"^\s*([A-Za-z_]+)\s*=\s*(.*?)\s*$")


@dataclass(frozen=True)
class QtInstall:
    path: Path
    version: str
    mkspec: str
    platform: str  # empty if the mkspec maps to no known platform
    archs: Tuple[str, ...]  # desktop: target architectures, Android: ABIs


@dataclass(frozen=True)
class DaemonQt:
    path: Path
    version: str
    source: str  # where the choice comes from, for the log

    @property
    def cmake_dir(self) -> Path:
        return self.path / "lib" / "cmake" / f"Qt{_version_key(self.version)[0]}"


@dataclass
class QtTarget:
    """One agent / test app build: a Qt installation and one architecture or ABI."""

    path: Path
    version: str
    platform: str
    kind: str  # one of KINDS, empty for a platform qtiva does not build for
    arch: str
    explicit: bool
    skip: str = ""  # reason why the target is not built, empty if it is built

    @property
    def version_key(self) -> Tuple[int, ...]:
        return _version_key(self.version)

    @property
    def major(self) -> int:
        return self.version_key[0]

    @property
    def minor(self) -> int:
        return self.version_key[1]

    @property
    def pack_name(self) -> str:
        if not self.kind:
            return "-"
        return f"qtiva-pack-{self.platform}-{self.arch}-qt{self.major}{self.minor}"


def _version_key(version: str) -> Tuple[int, ...]:
    return tuple(int(p) for p in version.split("."))


def _same_arch(a: str, b: str) -> bool:
    return _ARCH_ALIASES.get(a, a) == _ARCH_ALIASES.get(b, b)


def _disabled_reason(kind: str) -> str:
    return f"{kind} disabled"


def _read_text(path: Path) -> str:
    return path.read_text(errors="replace") if path.is_file() else ""


def _read_pri(path: Path) -> List[Tuple[str, str]]:
    result: List[Tuple[str, str]] = []
    for line in _read_text(path).splitlines():
        m = _PRI_ASSIGN_RE.match(line)
        if m:
            result.append((m.group(1), m.group(2)))
    return result


def _last_value(assignments: List[Tuple[str, str]], name: str) -> Optional[str]:
    # qconfig.pri assigns QT_ARCH in a host_build branch first and for the target last.
    value: Optional[str] = None
    for key, v in assignments:
        if key == name:
            value = v
    return value


def _platform_from_mkspec(mkspec: str) -> str:
    # Qt 5 device mkspecs live in a subdirectory, e.g. devices/linux-rasp-pi4-v3d-g++.
    name = mkspec.rsplit("/", 1)[-1]
    for prefix, platform in _MKSPEC_PLATFORMS:
        if name.startswith(prefix):
            return platform
    return ""


# =============================================================================
# Discovery
# =============================================================================

def probe_qt_installs(path: Path) -> List[QtInstall]:
    """Return the installations at `path`: system directories like /usr can hold both Qt 5 and Qt 6.

    `path` can also be the CMake directory of one of them, <prefix>/lib/cmake/Qt<major>.
    """
    majors: Sequence[int] = (QT6_VERSION_MAJOR, QT5_VERSION_MAJOR)
    for major in majors:
        if path.parts[-3:] == ("lib", "cmake", f"Qt{major}"):
            path = path.parents[2]
            majors = (major,)
            break

    installs = []
    for major in majors:
        install = _probe_qt_major(path, major)
        if install is not None:
            installs.append(install)

    return installs


def _probe_qt_major(path: Path, major: int) -> Optional[QtInstall]:
    cmake_dir = path / "lib" / "cmake" / f"Qt{major}"
    if not (cmake_dir / f"Qt{major}Config.cmake").is_file() and \
            not (cmake_dir / f"qt{major}-config.cmake").is_file():
        return None

    version: Optional[str] = None
    for name in (f"Qt{major}ConfigVersionImpl.cmake", f"Qt{major}ConfigVersion.cmake"):
        m = _VERSION_RE.search(_read_text(cmake_dir / name))
        if m:
            version = m.group(1)
            break
    if version is None:
        warn(f"Qt version not found in {cmake_dir} - skipping {path}")
        return None

    if major == QT6_VERSION_MAJOR:
        m = _QT6_MKSPEC_RE.search(_read_text(cmake_dir / "qt.toolchain.cmake"))
    else:
        mkspec_file = path / "lib" / "cmake" / "Qt5Core" / "Qt5CoreConfigExtrasMkspecDir.cmake"
        m = _QT5_MKSPEC_RE.search(_read_text(mkspec_file))
    mkspec = m.group(1) if m else ""
    platform = _platform_from_mkspec(mkspec)

    if platform == PLATFORM_ANDROID:
        abis = _last_value(_read_pri(path / "mkspecs" / "qdevice.pri"), "DEFAULT_ANDROID_ABIS")
        return QtInstall(path, version, mkspec, platform, tuple(abis.split()) if abis else ())

    qconfig = _read_pri(path / "mkspecs" / "qconfig.pri")
    archs = _last_value(qconfig, "QT_ARCHS")
    if not archs or archs.startswith("$$"):
        archs = _last_value(qconfig, "QT_ARCH")
    return QtInstall(path, version, mkspec, platform, tuple(archs.split()) if archs else ())


def _is_build_tree(path: Path) -> bool:
    return any((path / marker).exists() for marker in BUILD_TREE_MARKERS)


def search_qt_installs(root: Path, max_depth: int = QT_SEARCH_MAX_DEPTH) -> List[QtInstall]:
    """Find Qt installations under `root` (inclusive), at most `max_depth` levels deep.

    Does not descend into found installations, build trees, hidden directories
    or symbolic links.
    """
    found: List[QtInstall] = []

    def visit(path: Path, depth: int) -> None:
        if _is_build_tree(path):
            return
        installs = probe_qt_installs(path)
        if installs:
            found.extend(installs)
            return
        if depth >= max_depth:
            return
        try:
            entries = sorted(path.iterdir())
        except OSError:
            return
        for entry in entries:
            if entry.name.startswith(".") or entry.is_symlink() or not entry.is_dir():
                continue
            visit(entry, depth + 1)

    visit(root, 0)
    return found


def _abs(path: Path) -> Path:
    return Path(os.path.abspath(path.expanduser()))


def _install_targets(
    install: QtInstall,
    explicit: bool,
    host_platform: str,
    host_arch: str,
    android_abis: Sequence[str],
) -> List[QtTarget]:
    def target(kind: str, arch: str, skip: str = "") -> QtTarget:
        return QtTarget(install.path, install.version, install.platform or "unknown",
                        kind, arch, explicit, skip)

    if install.platform == PLATFORM_ANDROID:
        if not install.archs:
            return [target(KIND_ANDROID, "-", "no Android ABIs in mkspecs/qdevice.pri")]
        return [
            target(KIND_ANDROID, abi, "" if abi in android_abis else "ABI not selected")
            for abi in install.archs
        ]

    if install.platform == host_platform:
        # An installation without architecture info is assumed to match the host.
        if not install.archs or any(_same_arch(a, host_arch) for a in install.archs):
            return [target(KIND_DESKTOP, host_arch)]
        return [target(KIND_DESKTOP, install.archs[0],
                       f"not the host architecture ({host_arch})")]

    arch = install.archs[0] if install.archs else "-"
    return [target("", arch, f"unsupported platform ({install.mkspec or 'mkspec not found'})")]


def apply_disabled_kinds(targets: Sequence[QtTarget], disabled_kinds: Collection[str]) -> None:
    for target in targets:
        if not target.skip and target.kind in disabled_kinds:
            target.skip = _disabled_reason(target.kind)


def resolve_qt_targets(
    qt_dirs: Sequence[Path],
    host_platform: str,
    host_arch: str,
    android_abis: Sequence[str],
    disabled_kinds: Collection[str],
) -> List[QtTarget]:
    """Collect build targets from `qt_dirs`: installations and directories searched for them.

    Every target is returned; the ones that are not built carry a `skip` reason.
    """
    if not qt_dirs:
        die("No Qt directories given.")

    # Keyed by the resolved path and version so that one installation reached twice counts once.
    installs: Dict[Tuple[Path, str], Tuple[QtInstall, bool]] = {}
    for qt_dir in qt_dirs:
        path = _abs(qt_dir)
        found = probe_qt_installs(path)
        explicit = bool(found)
        if not explicit:
            found = search_qt_installs(path)
        if not found:
            die(f"No Qt installations found in: {path}")
        for install in found:
            key = (install.path.resolve(), install.version)
            if key not in installs or (explicit and not installs[key][1]):
                installs[key] = (install, explicit)

    targets: List[QtTarget] = []
    for install, explicit in installs.values():
        install_targets = _install_targets(install, explicit, host_platform, host_arch, android_abis)
        if explicit and not any(t.kind for t in install_targets):
            die(f"Qt installation for an unsupported platform: {install.path} "
                f"({install.mkspec or 'mkspec not found'})")
        targets += install_targets

    # Disabled kinds are applied after this, so a disabled desktop Qt can still be
    # the default daemon Qt.
    by_pack: Dict[str, List[QtTarget]] = {}
    for target in targets:
        if not target.skip:
            by_pack.setdefault(target.pack_name, []).append(target)
    for pack_name, group in by_pack.items():
        group.sort(key=lambda t: (not t.explicit, tuple(-v for v in t.version_key), str(t.path)))
        winner = group[0]
        for other in group[1:]:
            other.skip = f"duplicate of {winner.path}"
            if other.explicit == winner.explicit:
                warn(f"{pack_name}: using {winner.path} ({winner.version}), "
                     f"ignoring {other.path} ({other.version})")
    apply_disabled_kinds(targets, disabled_kinds)

    targets.sort(key=lambda t: (t.version_key, KINDS.index(t.kind) if t.kind else len(KINDS),
                                t.arch, str(t.path)))
    return targets


# =============================================================================
# Qt for the daemon
# =============================================================================

def _suits_daemon(version: str, min_versions: Sequence[str]) -> bool:
    """`min_versions` has one minimum per Qt major."""
    key = _version_key(version)
    return any(key[0] == m[0] and key >= m for m in map(_version_key, min_versions))


def _daemon_needs(min_versions: Sequence[str]) -> str:
    majors = " or ".join(f"Qt {_version_key(v)[0]} >= {v}" for v in min_versions)
    return f"the daemon needs a desktop {majors}"


def given_daemon_qt(
    project_qt: str,
    daemon_qt_dir: str,
    qmake: str,
    prefix_paths: Sequence[Path],
    host_platform: str,
    min_versions: Sequence[str],
) -> Optional[DaemonQt]:
    """The daemon Qt named by the embedding project, the user or the Qt Creator kit, in this order.

    None if nobody names one. A named Qt that does not suit is an error, not a reason to
    look further.
    """
    if project_qt:
        path, source = _abs(Path(project_qt)), "loaded by the embedding project"
        if daemon_qt_dir:
            wanted = probe_qt_installs(_abs(Path(daemon_qt_dir)))
            if not any(w.path.resolve() == p.path.resolve() and w.version == p.version
                       for w in wanted for p in probe_qt_installs(path)):
                die(f"QTIVA_DAEMON_QT_DIR={daemon_qt_dir}, but the project that embeds qtiva "
                    f"has already loaded Qt from {path}. Unset QTIVA_DAEMON_QT_DIR (CMake or "
                    "environment variable): the daemon is built with the Qt of the project.")
    elif daemon_qt_dir:
        path, source = _abs(Path(daemon_qt_dir)), "QTIVA_DAEMON_QT_DIR"
    elif qmake:
        lines = capture([qmake, "-query"]).splitlines()
        query = dict(line.split(":", 1) for line in lines if ":" in line)
        major = query["QT_VERSION"].split(".")[0]
        path = Path(query["QT_INSTALL_PREFIX"]) / "lib" / "cmake" / f"Qt{major}"
        source = "QT_QMAKE_EXECUTABLE"
    else:
        prefix_qt = next((p for p in map(_abs, prefix_paths) if probe_qt_installs(p)), None)
        if prefix_qt is None:
            return None
        path, source = prefix_qt, "CMAKE_PREFIX_PATH"

    installs = probe_qt_installs(path)
    if not installs:
        die(f"Not a Qt installation: {path} ({source})")
    suitable = [
        i for i in installs
        if i.platform in ("", host_platform) and _suits_daemon(i.version, min_versions)
    ]
    if not suitable:
        found = ", ".join(f"{i.version} for {i.platform or 'unknown platform'}" for i in installs)
        die(f"{path} ({source}) has {found}, but {_daemon_needs(min_versions)}.")
    best = max(suitable, key=lambda i: _version_key(i.version))
    return DaemonQt(best.path, best.version, source)


def highest_daemon_qt(targets: Sequence[QtTarget], min_versions: Sequence[str]) -> DaemonQt:
    """The highest suitable desktop Qt of the agents.

    Desktop targets disabled for the agents still count: the daemon needs a host Qt anyway.
    """
    candidates = [
        t for t in targets
        if t.kind == KIND_DESKTOP
        and t.skip in ("", _disabled_reason(KIND_DESKTOP))
        and _suits_daemon(t.version, min_versions)
    ]
    if not candidates:
        die(f"No suitable Qt among the found installations: {_daemon_needs(min_versions)}. "
            "Set QTIVA_DAEMON_QT_DIR.")
    best = max(candidates, key=lambda t: t.version_key)
    return DaemonQt(best.path, best.version, "highest in QTIVA_AGENT_QT_DIRS")


# =============================================================================
# Arguments, table, targets file
# =============================================================================

def add_qt_search_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--qt-dir",
        type=Path,
        action="append",
        default=[],
        help="Qt installation, or a directory searched recursively for them (repeatable). "
             "Installations given directly win over the found ones.",
    )
    parser.add_argument(
        "--android-abis",
        default=",".join(ANDROID_ABIS),
        help=f"Comma-separated Android ABIs to build (default: {','.join(ANDROID_ABIS)}).",
    )
    for kind in KINDS:
        parser.add_argument(f"--skip-{kind}", action="store_true", help=f"Skip {kind} builds")


def disabled_kinds(args: argparse.Namespace) -> Set[str]:
    return {kind for kind in KINDS if getattr(args, f"skip_{kind}")}


def parse_android_abis(value: str) -> List[str]:
    return [abi for abi in (part.strip() for part in value.split(",")) if abi]


def log_qt_targets(targets: Sequence[QtTarget]) -> None:
    log("Qt installations:")
    rows = [("Qt", "platform", "arch", "pack", "path")]
    for t in targets:
        path = str(t.path) + (f"  [skipped: {t.skip}]" if t.skip else "")
        rows.append((t.version, t.platform, t.arch, t.pack_name, path))
    widths = [max(len(row[i]) for row in rows) for i in range(4)]
    for row in rows:
        info("    " + "  ".join(cell.ljust(width) for cell, width in zip(row, widths)) + "  " + row[4])


def save_qt_targets(path: Path, targets: Sequence[QtTarget], daemon: DaemonQt) -> None:
    data = {
        "daemon": {
            "path": daemon.path.as_posix(),
            "version": daemon.version,
            "cmake_dir": daemon.cmake_dir.as_posix(),
        },
        "targets": [
            {
                "path": str(t.path),
                "version": t.version,
                "platform": t.platform,
                "kind": t.kind,
                "arch": t.arch,
                "explicit": t.explicit,
                "skip": t.skip,
            }
            for t in targets
        ],
    }
    text = json.dumps(data, indent=2) + "\n"
    # Keep the file untouched when nothing changed: build targets depend on it.
    if path.is_file() and path.read_text() == text:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def load_qt_targets(path: Path) -> List[QtTarget]:
    if not path.is_file():
        die(f"Qt installations file does not exist: {path}")
    data = json.loads(path.read_text())
    return [
        QtTarget(
            path=Path(t["path"]),
            version=t["version"],
            platform=t["platform"],
            kind=t["kind"],
            arch=t["arch"],
            explicit=t["explicit"],
            skip=t["skip"],
        )
        for t in data["targets"]
    ]

"""Common Qt build infrastructure shared between the Qt build scripts.

Contains git constants (SHA, labels, repo URL), directory naming conventions,
git helper functions (super repo, worktrees, init-repository), the build
description types (`QtSource`, `QtBuild`) and the engine (`build_qt`) that
turns a description into configure / build / install runs.

The concrete descriptions live in `buildlib/qtspecs.py`.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple

from buildlib.android import android_ndk_host_tag, detect_ndk_version
from buildlib.constants import ANDROID_NDK_VERSION, QT5_VERSION_MAJOR, QT6_VERSION_MAJOR
from buildlib.log import log, warn, die
from buildlib.platform import is_windows, find_make, JOBS
from buildlib.process import run, capture, is_dry_run


# --- Git ----------------------------------------------------------------------
QT_SUPER_REPO_HTTPS_URL: Final[str] = "https://invent.kde.org/qt/qt/qt5.git"

QT515_SUPER_SHA: Final[str] = "90894f3e34b407c0f4b87908099943dd2c1685c1"
QT65_SUPER_SHA: Final[str] = "90b45476a640bb7a616347a4b7c1fc1a7e8d8d08"
QT68_SUPER_SHA: Final[str] = "5ffb309286316d6e90123925d0cc72d0adb9294b"

QT515_LABEL: Final[str] = "5.15.19"
QT65_LABEL: Final[str] = "6.5.11"
QT68_LABEL: Final[str] = "6.8.6"

# --- Worktree directory names -------------------------------------------------
WT_QT515_NAME: Final[str] = "qt-5.15"
WT_QT65_NAME: Final[str] = "qt-6.5"
WT_QT68_NAME: Final[str] = "qt-6.8"

# --- Build & Install roots (relative to repo_path/..) ------------------------
BUILD_QT_PREFIX_DIRNAME: Final[str] = "build-qt-"
BUILD_QT_ANDROID_SUFFIX_DIRNAME: Final[str] = "-Android"
INSTALL_QT_PREFIX_DIRNAME: Final[str] = "Qt-"
INSTALL_QT_ANDROID_SUFFIX_DIRNAME: Final[str] = "-Android"

# --- Patches ------------------------------------------------------------------
TOOLS_DIR: Final[Path] = Path(__file__).resolve().parent.parent
QT_PATCHES_DIR: Final[Path] = TOOLS_DIR / "qt-patches"
PATCH_FILE_EXTS: Final[Tuple[str, ...]] = (".patch", ".diff")

# --- Platforms ----------------------------------------------------------------
PLATFORM_LINUX: Final[str] = "linux"
PLATFORM_MACOS: Final[str] = "macos"
PLATFORM_ANDROID: Final[str] = "android"
PLATFORM_WINDOWS: Final[str] = "windows"


# =============================================================================
# Build descriptions
# =============================================================================

@dataclass(frozen=True)
class QtSource:
    version: str
    super_sha: str
    worktree: str

    @property
    def major(self) -> int:
        return int(self.version.split(".")[0])


@dataclass(frozen=True)
class QtBuild:
    """Everything needed to configure one Qt build (one platform of one source).

    `patch_dirs` are directories laid out as `<dir>/<module>/*.patch`; every
    patch found there is applied (a missing directory means no patches).
    `copy_sources` are source-tree subdirectories copied verbatim into
    `<install>/Src/<subdir>` after installation.
    """
    source: QtSource
    platform: str
    modules: Tuple[str, ...]
    configure_args: Tuple[str, ...]
    patch_dirs: Tuple[Path, ...] = ()
    android_abis: Tuple[str, ...] = ()
    copy_sources: Tuple[str, ...] = ()

    @property
    def qt_major(self) -> int:
        return self.source.major


@dataclass(frozen=True)
class AndroidToolchain:
    sdk: Path
    ndk: Path


# =============================================================================
# Git / repo setup
# =============================================================================

def ensure_super_repo(repo_path: Path) -> None:
    if (repo_path / ".git").exists() or (repo_path / ".git").is_file():
        log(f"Super repo exists: {repo_path}")
        return
    log(f"Cloning super repo via HTTPS into: {repo_path}")
    repo_path.parent.mkdir(parents=True, exist_ok=True)
    run(["git", "clone", QT_SUPER_REPO_HTTPS_URL, str(repo_path)])


def ensure_worktree(repo_path: Path, worktree_path: Path, ref: str) -> None:
    if worktree_path.exists() and worktree_path.is_dir():
        head = capture(["git", "-C", str(worktree_path), "rev-parse", "HEAD"]).strip()
        if head != ref:
            # An existing worktree is never moved automatically:
            # its submodules and build directories may hold work in progress.
            die(
                f"Worktree {worktree_path} is at {head}, expected {ref}.\n"
                f"  Move it with:\n"
                f"    git -C {worktree_path} checkout --detach {ref}\n"
                f"    git -C {worktree_path} submodule update --recursive\n"
                f"  or remove it (git -C {repo_path} worktree remove {worktree_path}) "
                f"and rerun."
            )
        log(f"Worktree exists: {worktree_path} @ {ref}")
        return
    # A worktree directory deleted by hand stays registered and blocks `worktree add`.
    run(["git", "-C", str(repo_path), "worktree", "prune"])
    ensure_commit(repo_path, ref)
    worktree_path.parent.mkdir(parents=True, exist_ok=True)
    log(f"Creating worktree: {worktree_path} @ {ref}")
    run(["git", "-C", str(repo_path), "worktree", "add", str(worktree_path), ref])


def _has_commit(repo_path: Path, ref: str) -> bool:
    out = capture(
        ["git", "-C", str(repo_path), "rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}"],
        check=False,
    )
    return bool(out.strip())


def ensure_commit(repo_path: Path, ref: str) -> None:
    """Fetch the super repo if `ref` (e.g. a freshly bumped Qt SHA) is not local yet."""
    if _has_commit(repo_path, ref):
        return
    log(f"{ref} is not in {repo_path}, fetching origin")
    run(["git", "-C", str(repo_path), "fetch", "--tags", "--recurse-submodules=no", "origin"])
    if not is_dry_run() and not _has_commit(repo_path, ref):
        die(f"{ref} not found in {repo_path} even after fetching origin")


def run_init_repository(src: Path, module_subset: Tuple[str, ...]) -> None:
    subset_str = ",".join(module_subset)
    init_repo = src / "init-repository"
    init_repo_pl = src / "init-repository.pl"

    if is_windows() and init_repo_pl.exists():
        # Qt 6 can have init-repository as a /bin/sh wrapper. Running that
        # wrapper through Perl fails on Windows with: "Can't exec /bin/sh".
        # Prefer the real Perl script whenever it is present.
        cmd = ["perl", str(init_repo_pl), f"--module-subset={subset_str}", "-f"]
    elif init_repo.exists():
        if is_windows():
            cmd = ["perl", str(init_repo), f"--module-subset={subset_str}", "-f"]
        else:
            cmd = [str(init_repo), f"--module-subset={subset_str}", "-f"]
    elif init_repo_pl.exists():
        cmd = ["perl", str(init_repo_pl), f"--module-subset={subset_str}", "-f"]
    else:
        die(f"init-repository not found in {src}")
    run(cmd, cwd=src)


def reset_all_submodules(worktree: Path) -> None:
    log(f"Resetting all submodules in {worktree.name}")
    run(["git", "-C", str(worktree), "submodule", "foreach", "git", "reset", "--hard", "HEAD"])
    # `reset --hard` does not remove files added by patches.
    run(["git", "-C", str(worktree), "submodule", "foreach", "git", "clean", "-fd"])


def list_gitmodules(src: Path) -> Tuple[str, ...]:
    """All submodule names declared by the supermodule, initialised or not."""
    gitmodules = src / ".gitmodules"
    if not gitmodules.is_file():
        die(f".gitmodules not found in {src}")
    return tuple(re.findall(r'\[submodule\s+"([^"]+)"\]', gitmodules.read_text(encoding="utf-8")))


def skip_args(src: Path, modules: Tuple[str, ...]) -> Tuple[str, ...]:
    """`-skip <module>` for every submodule that is not part of this build.

    init-repository only clones the module subset, but a worktree shared between
    builds (or reused after a module was dropped from the list) can still hold
    initialised modules that configure would otherwise pick up.
    """
    args: List[str] = []
    for name in list_gitmodules(src):
        if name not in modules:
            args += ["-skip", name]
    return tuple(args)


# =============================================================================
# Patching
# =============================================================================

def _git_apply_patch(module_dir: Path, patch_file: Path) -> bool:
    if is_dry_run():
        return True
    check = subprocess.run(
        ["git", "-C", str(module_dir), "apply", "--check", str(patch_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if check.returncode != 0:
        return False

    run(["git", "-C", str(module_dir), "apply", str(patch_file)])
    return True


def _patch_files_in(dir_path: Path) -> List[Path]:
    return sorted(p for p in dir_path.iterdir() if p.is_file() and p.suffix in PATCH_FILE_EXTS)


def apply_patches(src: Path, patch_dirs: Tuple[Path, ...]) -> None:
    """Apply every `<patch_dir>/<module>/*.patch` to the source tree.

    A patch is picked up as soon as it is placed under the right path. The
    module must be an initialised submodule of this build: an uninitialised
    one exists as an empty directory in which `git apply` silently ignores
    every path, so that case is an error rather than a no-op.
    """
    for patch_dir in patch_dirs:
        if not patch_dir.is_dir():
            continue
        for module_dir in sorted(patch_dir.iterdir()):
            if not module_dir.is_dir():
                continue
            patches = _patch_files_in(module_dir)
            if not patches:
                continue

            module = module_dir.name
            target_dir = src / module
            if not (target_dir / ".git").exists():
                die(
                    f"Patches exist for module {module} ({module_dir}) but it is not "
                    f"initialised in {src} - add it to the module list or remove the patches"
                )

            log(f"Applying patches from {patch_dir.relative_to(TOOLS_DIR)} -> {module}")
            for pf in patches:
                if _git_apply_patch(target_dir, pf):
                    log(f"  [applied] {pf.name}")
                else:
                    die(f"Patch does not apply to {module}: {pf}")


# =============================================================================
# Build helpers
# =============================================================================

def clean_build_directory(build_dir: Path, clean_build_dir: bool) -> None:
    if clean_build_dir and build_dir.exists():
        log(f"Removing build directory: {build_dir}")
        shutil.rmtree(build_dir)


def find_configure(src: Path) -> Path:
    if is_windows():
        configure = src / "configure.bat"
    else:
        configure = src / "configure"
    if not configure.exists():
        die(f"configure not found: {configure}")
    return configure


def make_build_cmd(make_cmd: str, jobs: int) -> List[str]:
    """Build the make command with appropriate parallelism flag."""
    name = Path(make_cmd).stem.lower()
    if name == "nmake":
        # nmake does not support -j
        return [make_cmd]
    return [make_cmd, f"-j{jobs}"]


def copy_source_dirs(src: Path, subdirs: Tuple[str, ...], install_root: Path) -> None:
    for subdir in subdirs:
        source = src / subdir
        dest = install_root / "Src" / subdir
        if not source.is_dir():
            die(f"Source directory to copy not found: {source}")
        log(f"Copying sources {subdir} -> {dest}")
        if is_dry_run():
            continue
        if dest.exists():
            shutil.rmtree(dest)
        shutil.copytree(source, dest, symlinks=True)


# =============================================================================
# Engine
# =============================================================================

def _configure_build_install(
    build: QtBuild,
    src: Path,
    build_dir: Path,
    prefix: Path,
    extprefix: Optional[Path],
    extra_args: Tuple[str, ...],
    env: Optional[Dict[str, str]],
    make_cmd: Optional[str],
    clean_build_dir: bool,
) -> None:
    name = prefix.name
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)

    cmd = [str(configure), "-prefix", str(prefix)]
    if extprefix is not None:
        cmd += ["-extprefix", str(extprefix)]
    cmd += [*skip_args(src, build.modules), *build.configure_args, *extra_args]
    log(f"Configuring Qt{build.qt_major} {build.platform} ({name})")
    run(cmd, cwd=build_dir, env=env)

    if build.qt_major == QT5_VERSION_MAJOR:
        make = make_cmd or find_make()
        build_env = env
        if is_windows():
            # After configure, qtbase/bin/ may contain bootstrap tools (qmake,
            # moc, etc.) needed by subsequent module builds.
            build_env = dict(env if env is not None else os.environ)
            qtbase_bin = build_dir / "qtbase" / "bin"
            if qtbase_bin.is_dir():
                build_env["PATH"] = f"{qtbase_bin}{os.pathsep}{build_env.get('PATH', '')}"

        log(f"Building Qt{build.qt_major} {build.platform} ({name})")
        run(make_build_cmd(make, JOBS), cwd=build_dir, env=build_env)

        log(f"Installing Qt{build.qt_major} {build.platform} ({name})")
        run([make, "install"], cwd=build_dir, env=build_env)
    else:
        log(f"Building Qt{build.qt_major} {build.platform} ({name})")
        run(["cmake", "--build", ".", "--parallel", str(JOBS)], cwd=build_dir, env=env)

        log(f"Installing Qt{build.qt_major} {build.platform} ({name})")
        run(["cmake", "--install", "."], cwd=build_dir, env=env)

    if build.copy_sources:
        copy_source_dirs(src, build.copy_sources, extprefix or prefix)

    clean_build_directory(build_dir, clean_build_dir)


def build_qt(
    build: QtBuild,
    *,
    src: Path,
    build_dir: Path,
    prefix: Path,
    extprefix: Optional[Path] = None,
    env: Optional[Dict[str, str]] = None,
    make_cmd: Optional[str] = None,
    android: Optional[AndroidToolchain] = None,
    host_prefix: Optional[Path] = None,
    clean_build_dir: bool = False,
) -> None:
    """Configure, build and install one `QtBuild` from the worktree `src`.

    Desktop / Windows: one configure run into `prefix`.
    Qt 5 Android: one multi-ABI run into `prefix`.
    Qt 6 Android: one run per ABI into `<prefix>-<abi>` (needs `host_prefix`,
    the desktop Qt of the same version).
    Patches are applied once before and the submodules are reset once after
    all runs, so the worktree is left clean for the next build.
    """
    apply_patches(src, build.patch_dirs)

    if build.platform != PLATFORM_ANDROID:
        _configure_build_install(
            build, src, build_dir, prefix, extprefix, (), env, make_cmd, clean_build_dir,
        )
        reset_all_submodules(src)
        return

    if android is None:
        die(f"Android toolchain is required to build {build.source.version} for Android")
        return  # unreachable

    ndk_version = detect_ndk_version(android.ndk)
    if ndk_version != ANDROID_NDK_VERSION:
        warn(f"Android NDK {ndk_version} found, expected {ANDROID_NDK_VERSION}")

    if build.qt_major == QT5_VERSION_MAJOR:
        extra = (
            "-android-ndk", str(android.ndk),
            "-android-sdk", str(android.sdk),
            "-android-ndk-host", android_ndk_host_tag(android.ndk),
            "-android-abis", ",".join(build.android_abis),
        )
        _configure_build_install(
            build, src, build_dir, prefix, extprefix, extra, env, make_cmd, clean_build_dir,
        )
    elif build.qt_major == QT6_VERSION_MAJOR:
        if host_prefix is None:
            die(f"Qt {build.source.version} Android build requires the desktop host Qt")
            return  # unreachable
        # Qt 6 Android requires a separate build/install directory per ABI.
        for abi in build.android_abis:
            extra = (
                "-qt-host-path", str(host_prefix),
                "-android-sdk", str(android.sdk),
                "-android-ndk", str(android.ndk),
                "-android-abis", abi,
            )
            abi_extprefix = Path(f"{extprefix}-{abi}") if extprefix is not None else None
            _configure_build_install(
                build, src, Path(f"{build_dir}-{abi}"), Path(f"{prefix}-{abi}"),
                abi_extprefix, extra, env, make_cmd, clean_build_dir,
            )
    else:
        die(f"Unknown Qt major version: {build.qt_major}")

    reset_all_submodules(src)

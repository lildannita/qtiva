"""Common Qt build infrastructure shared between Unix and Windows scripts.

Contains git constants (SHA, labels, repo URL), directory naming conventions,
git helper functions (super repo, worktrees, init-repository), patch
infrastructure, and build utilities.
"""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path
from typing import Final, List, Optional, Tuple

from buildlib.log import log, die
from buildlib.platform import is_windows
from buildlib.process import run


# --- Git ----------------------------------------------------------------------
QT_SUPER_REPO_HTTPS_URL: Final[str] = "https://invent.kde.org/qt/qt/qt5.git"

QT515_SUPER_SHA: Final[str] = "b966a9ddb282501e772dd6aad66a7b8cb1d6559a"
# QT62_SUPER_SHA: Final[str] = "ddc22d5d868e82f1348523fa64f24d4df58e29b9"
QT65_SUPER_SHA: Final[str] = "a2204e70bed0f4dc57e4b2a60f63e88de0e48dc0"
QT68_SUPER_SHA: Final[str] = "5d18cb403cc6f0335570a693cf7cde9092eb2f2b"

QT515_LABEL: Final[str] = "5.15.18"
# QT62_LABEL: Final[str] = "6.2.13"
QT65_LABEL: Final[str] = "6.5.8"
QT68_LABEL: Final[str] = "6.8.3"

# --- Worktree directory names -------------------------------------------------
WT_QT515_NAME: Final[str] = "qt-5.15"
# WT_QT62_NAME: Final[str] = "qt-6.2"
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
        log(f"Worktree exists: {worktree_path}")
        return
    worktree_path.parent.mkdir(parents=True, exist_ok=True)
    log(f"Creating worktree: {worktree_path} @ {ref}")
    run(["git", "-C", str(repo_path), "worktree", "add", str(worktree_path), ref])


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
    subprocess.run(
        ["git", "-C", str(worktree), "submodule", "foreach", "git", "reset", "--hard", "HEAD"],
        check=True,
    )


# =============================================================================
# Patching
# =============================================================================

def _patch_files_in(dir_path: Path) -> List[Path]:
    if not dir_path.exists():
        return []
    return sorted([p for p in dir_path.iterdir() if p.is_file() and p.suffix in PATCH_FILE_EXTS])


def _git_apply_patch(module_dir: Path, patch_file: Path) -> bool:
    patch_bytes = patch_file.read_bytes()

    p = subprocess.run(
        ["git", "-C", str(module_dir), "apply", "--check"],
        input=patch_bytes,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if p.returncode != 0:
        return False

    run(["git", "-C", str(module_dir), "apply", str(patch_file)])
    return True


def apply_patches(src: Path, prefix: Path, patch_set_name: Optional[str] = None) -> None:
    """Apply patches from qt-patches/{name}/ to the source tree.

    If *patch_set_name* is given it overrides the default lookup key
    (which is ``prefix.name``).  This allows applying a shared patch set
    (e.g. ``Qt-5.15.18-Windows``) independently of the install prefix.
    """
    name = patch_set_name or prefix.name
    patch_set_dir = QT_PATCHES_DIR / name
    if not patch_set_dir.is_dir():
        return

    # Discover modules with patches
    for module_dir in sorted(patch_set_dir.iterdir()):
        if not module_dir.is_dir():
            continue
        patches = _patch_files_in(module_dir)
        if not patches:
            continue

        target_dir = src / module_dir.name
        if not target_dir.exists():
            die(f"Module directory missing, can't apply patches: {target_dir}")

        log(f"Applying patches for [{name}] -> {module_dir.name}")
        for pf in patches:
            if _git_apply_patch(target_dir, pf):
                log(f"  [applied] {pf.name}")
            else:
                die(f"Patch does not apply to {module_dir.name}: {pf}")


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

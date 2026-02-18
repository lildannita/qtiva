#!/usr/bin/env python3
# -*- coding: utf-8 -*-

from __future__ import annotations

import argparse
# import atexit
import os
import platform
# import re
import shlex
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple
from rich.console import Console

# --- Git ----------------------------------------------------------------------
# QT_SUPER_REPO_SSH_URL: Final[str] = "git@invent.kde.org:qt/qt/qt5.git"
QT_SUPER_REPO_HTTPS_URL: Final[str] = "https://invent.kde.org/qt/qt/qt5.git"
QT_SUPER_DIRNAME_DEFAULT: Final[str] = "qt5-kde-super"

QT515_SUPER_SHA: Final[str] = "b966a9ddb282501e772dd6aad66a7b8cb1d6559a"
QT62_SUPER_SHA: Final[str] = "ddc22d5d868e82f1348523fa64f24d4df58e29b9"
QT65_SUPER_SHA: Final[str] = "a2204e70bed0f4dc57e4b2a60f63e88de0e48dc0"
QT68_SUPER_SHA: Final[str] = "5d18cb403cc6f0335570a693cf7cde9092eb2f2b"

QT515_LABEL: Final[str] = "5.15.18"
QT62_LABEL: Final[str] = "6.2.13"
QT65_LABEL: Final[str] = "6.5.8"
QT68_LABEL: Final[str] = "6.8.3"
QT_ANDROID_SUFFIX: Final[str] = "-Android"

# --- Worktree directory names -------------------------------
WT_QT515_NAME: Final[str] = "qt-5.15"
WT_QT62_NAME: Final[str] = "qt-6.2"
WT_QT65_NAME: Final[str] = "qt-6.5"
WT_QT68_NAME: Final[str] = "qt-6.8"

# --- Build & Install roots (relative to repo_path/..) ------------------------
BUILD_QT_PREFIX_DIRNAME: Final[str] = "build-qt-"
INSTALL_QT_PREFIX_DIRNAME: Final[str] = "Qt-"
QT_ANDROID_SUFFIX_DIRNAME: Final[str] = "-android"

# --- Module lists -------------------------------------------------------------
QT5_MODULES_LIST: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qtgraphicaleffects",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qtremoteobjects",
    "qttranslations",
    "qtquickcontrols",
    "qtquickcontrols2",
    "qtimageformats"
)
QT6_MODULES_LIST: Final[Tuple[str, ...]] = (
    "qtbase",
    "qtdeclarative",
    "qttools",
    "qtsvg",
    "qtvirtualkeyboard",
    "qtremoteobjects",
    "qttranslations",
    "qtshadertools",
    "qtimageformats"
)

# --- Configure args -----------------------------------------------------------
QT_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    "-v",
    "-release",
    "-opensource",
    "-confirm-license",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-use-gold-linker",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-ftp",
    "-no-feature-http",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    "-no-feature-textodfwriter",
    "-no-feature-textmarkdownwriter",
    "-no-feature-pdf",
    "-recheck-all"
)
QT_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    *QT_CONFIGURE_BASE_ARGS,
    "-sysconfdir", "/etc/xdg"
)
QT_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    *QT_CONFIGURE_BASE_ARGS,
    "-device-option", "QMAKE_APPLE_DEVICE_ARCHS=arm64"
)
QT_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    *QT_CONFIGURE_BASE_ARGS,
    "-xplatform", "android-clang",
    "--disable-rpath",
    "-no-qml-debug",
    "-no-dbus",
)

# --- Patches ------------------------------------------------------------------
BASE_DIR: Final[Path] = Path(__file__).resolve().parent
QT_ANDROID_515_PATCHES_DIR: Final[Path] = BASE_DIR / "qt-patches" / f"qt-{QT515_LABEL}-android"
QT_ANDROID_515_PATCHES_DIR_QTBASE: Final[Path] = QT_ANDROID_515_PATCHES_DIR / "qtbase"
QT_ANDROID_515_PATCHES_DIR_QTDECL: Final[Path] = QT_ANDROID_515_PATCHES_DIR / "qtdeclarative"
PATCH_FILE_EXTS: Final[Tuple[str, ...]] = (".patch", ".diff")

# --- Required tools -----------------------------------------------------------
REQUIRED_TOOLS: Tuple[str, ...] = ("git", "perl", "cmake", "ssh", "ssh-agent", "ssh-add")
JOBS = os.cpu_count() or 1

# =============================================================================
# Logging
# =============================================================================

console = Console(stderr=True)
def log(msg: str) -> None:
    console.print("[cyan][qtbuild][/cyan] " + msg)

def warn(msg: str) -> None:
    console.print("[yellow][qtbuild][WARN][/yellow] " + msg)

def die(msg: str, code: int = 1) -> None:
    console.print("[red][qtbuild][ERROR][/red] " + msg)
    raise SystemExit(code)

# =============================================================================
# System helpers
# =============================================================================

def which(cmd: str) -> Optional[str]:
    from shutil import which as _which
    return _which(cmd)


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


# =============================================================================
# SSH agent helpers
# =============================================================================

# @dataclass
# class SshAgent:
#     env: Dict[str, str]
#     started_by_us: bool

#     def kill(self) -> None:
#         if not self.started_by_us:
#             return
#         log("Stopping temporary ssh-agent")
#         run(["ssh-agent", "-k"], env=self.env, check=False)


# def parse_ssh_agent_output(out: str) -> Dict[str, str]:
#     env: Dict[str, str] = {}
#     for line in out.splitlines():
#         m = re.match(r"^(SSH_AUTH_SOCK|SSH_AGENT_PID)=([^;]+);", line.strip())
#         if m:
#             env[m.group(1)] = m.group(2)
#     return env


# def ensure_ssh_agent(base_env: Dict[str, str]) -> SshAgent:
#     env = dict(base_env)

#     def agent_exists_and_has_keys() -> Tuple[bool, bool]:
#         if "SSH_AUTH_SOCK" not in env:
#             return False, False
#         p = subprocess.run(["ssh-add", "-l"], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
#         combined = (p.stdout + p.stderr).lower()
#         if p.returncode != 0 and "no identities" not in combined:
#             return False, False
#         has_keys = ("no identities" not in combined) and (p.returncode == 0)
#         return True, has_keys

#     exists, has_keys = agent_exists_and_has_keys()
#     if exists:
#         log("Using existing ssh-agent")
#         if not has_keys:
#             warn("ssh-agent has no keys loaded; running ssh-add (will prompt for passphrase).")
#             if not sys.stdin.isatty():
#                 die("No TTY available for passphrase input. Start ssh-agent/ssh-add beforehand or use SSH_ASKPASS.")
#             cmd = ["ssh-add"]
#             run(cmd, env=env)
#         return SshAgent(env=env, started_by_us=False)

#     log("No ssh-agent detected; starting a temporary ssh-agent")
#     if not sys.stdin.isatty():
#         die("No TTY available for passphrase input. Start ssh-agent/ssh-add beforehand or use SSH_ASKPASS.")
#     out = capture(["ssh-agent", "-s"], env=env)
#     agent_env = parse_ssh_agent_output(out)
#     if "SSH_AUTH_SOCK" not in agent_env or "SSH_AGENT_PID" not in agent_env:
#         die("Failed to parse ssh-agent environment.")
#     env.update(agent_env)

#     agent = SshAgent(env=env, started_by_us=True)
#     atexit.register(agent.kill)

#     cmd = ["ssh-add"]
#     run(cmd, env=env)

#     return agent


# =============================================================================
# Platform helpers
# =============================================================================

def is_linux() -> bool:
    return sys.platform.startswith("linux")

def is_macos() -> bool:
    return sys.platform == "darwin"

def android_ndk_host_tag() -> str:
    arch = platform.machine().lower()
    if is_linux():
        return "linux-x86_64"
    if is_macos():
        return "darwin-arm64" if arch in ("arm64", "aarch64") else "darwin-x86_64"
    os_id = sys.platform
    die(f"{os_id} is not supported by this script.")
    return "unknown"


def find_make() -> str:
    for candidate in ("make", "gmake"):
        p = which(candidate)
        if p:
            return p
    die("Neither make nor gmake found in PATH.")
    return "make"


def find_ninja() -> List[str]:
    if which("ninja"):
        return ["-G", "Ninja"]
        # return ["-cmake-generator", "Ninja"]
    return []


# =============================================================================
# Git / repo setup
# =============================================================================

def ensure_super_repo(repo_path: Path, env: Dict[str, str]) -> None:
    if (repo_path / ".git").exists() or (repo_path / ".git").is_file():
        log(f"Super repo exists: {repo_path}")
        return
    # log(f"Cloning super repo via SSH into: {repo_path}")
    log(f"Cloning super repo via HTTPS into: {repo_path}")
    repo_path.parent.mkdir(parents=True, exist_ok=True)
    # run(["git", "clone", QT_SUPER_REPO_SSH_URL, str(repo_path)], env=env)
    run(["git", "clone", QT_SUPER_REPO_HTTPS_URL, str(repo_path)], env=env)


# def git_fetch_all(repo_path: Path, env: Dict[str, str]) -> None:
#     log("Fetching refs and tags")
#     run(["git", "-C", str(repo_path), "fetch", "--all", "--tags"], env=env)


def ensure_worktree(repo_path: Path, worktree_path: Path, ref: str, env: Dict[str, str]) -> None:
    if worktree_path.exists():
        log(f"Worktree exists: {worktree_path}")
        return
    worktree_path.parent.mkdir(parents=True, exist_ok=True)
    log(f"Creating worktree: {worktree_path} @ {ref}")
    run(["git", "-C", str(repo_path), "worktree", "add", str(worktree_path), ref], env=env)


def run_init_repository(src: Path, module_subset: Tuple[str, ...], env: Dict[str, str]) -> None:
    subset_str = ",".join(module_subset)
    init_repo = src / "init-repository"
    init_repo_pl = src / "init-repository.pl"
    if init_repo.exists():
        cmd = [str(init_repo), f"--module-subset={subset_str}", "-f"]
    elif init_repo_pl.exists():
        cmd = ["perl", str(init_repo_pl), f"--module-subset={subset_str}", "-f"]
    else:
        die(f"init-repository not found in {src}")
    run(cmd, cwd=src, env=env)


# =============================================================================
# Patching (Qt 5.15 Android)
# =============================================================================

def patch_files_in(dir_path: Path) -> List[Path]:
    if not dir_path.exists():
        return []
    return sorted([p for p in dir_path.iterdir() if p.is_file() and p.suffix in PATCH_FILE_EXTS])


def git_apply_patch(module_dir: Path, patch_file: Path, env: Dict[str, str]) -> bool:
    patch_bytes = patch_file.read_bytes()

    p = subprocess.run(
        ["git", "-C", str(module_dir), "apply", "--check"],
        input=patch_bytes,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=env
    )
    if p.returncode != 0:
        return False

    run(["git", "-C", str(module_dir), "apply", str(patch_file)], env=env)
    return True


def apply_qt515_android_patches(worktree: Path, env: Dict[str, str]) -> None:
    qtbase_dir = worktree / "qtbase"
    qtdecl_dir = worktree / "qtdeclarative"
    if not qtbase_dir.exists() or not qtdecl_dir.exists():
        die("qtbase/qtdeclarative missing. Run init-repository first.")

    subprocess.run(["git", "-C", str(qtbase_dir), "reset", "--hard", "HEAD"], check=True, env=env)
    subprocess.run(["git", "-C", str(qtdecl_dir), "reset", "--hard", "HEAD"], check=True, env=env)

    base_patches = patch_files_in(QT_ANDROID_515_PATCHES_DIR_QTBASE)
    decl_patches = patch_files_in(QT_ANDROID_515_PATCHES_DIR_QTDECL)

    if base_patches or decl_patches:
        log(f"Applying Qt 5.15 Android patches (structured) from: {QT_ANDROID_515_PATCHES_DIR}")
        for pf in base_patches:
            if git_apply_patch(qtbase_dir, pf, env):
                log(f"[applied] {pf.name} -> qtbase");
            else:
                die(f"Patch does not apply to qtbase: {pf}")

        for pf in decl_patches:
            if git_apply_patch(qtdecl_dir, pf, env):
                log(f"[applied] {pf.name} -> qtdeclarative");
            else:
                die(f"Patch does not apply to qtdeclarative: {pf}")

    else:
        warn(f"No patch files found in: {QT_ANDROID_515_PATCHES_DIR}")
        return


# =============================================================================
# Build helpers
# =============================================================================

def looks_like_qt6_installed(prefix: Path) -> bool:
    return (prefix / "bin" / "qtpaths").exists() or (prefix / "bin" / "qtpaths6").exists()

def find_configure(src: Path) -> Path:
    configure = src / "configure"
    if not configure.exists():
        die(f"configure not found: {configure}")
    return configure    

def build_qt6_desktop(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    env: Dict[str, str]
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    configure_args = QT_CONFIGURE_LINUX_ARGS if is_linux() else QT_CONFIGURE_MACOS_ARGS

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *configure_args,
        *find_ninja()
    ]
    log(f"Configuring Qt6 desktop ({name})")
    run(cmd, cwd=build_dir, env=env)

    log(f"Building Qt6 desktop ({name})")
    run(["cmake", "--build", ".", "--parallel", str(JOBS)], cwd=build_dir, env=env)

    log(f"Installing Qt6 desktop ({name})")
    run(["cmake", "--install", "."], cwd=build_dir, env=env)


def build_qt6_android(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    host_prefix: Path,
    android_sdk: Path,
    android_ndk: Path,
    env: Dict[str, str]
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    
    cmd = [
        str(configure),
        "-prefix", str(prefix),
        "-qt-host-path", str(host_prefix),
        "-android-sdk", str(android_sdk),
        "-android-ndk", str(android_ndk),
        *QT_CONFIGURE_ANDROID_ARGS,
        *find_ninja()
    ]
    log(f"Configuring Qt6 android ({name})")
    run(cmd, cwd=build_dir, env=env)

    log(f"Building Qt6 android ({name})")
    run(["cmake", "--build", ".", "--parallel", str(JOBS)], cwd=build_dir, env=env)

    log(f"Installing Qt6 android ({name})")
    run(["cmake", "--install", "."], cwd=build_dir, env=env)


def build_qt5_desktop(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    env: Dict[str, str],
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    make_cmd = find_make()
    configure_args = QT_CONFIGURE_LINUX_ARGS if is_linux() else QT_CONFIGURE_MACOS_ARGS

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *configure_args
    ]
    log(f"Configuring Qt5 desktop ({name})")
    run(cmd, cwd=build_dir, env=env)

    log(f"Building Qt5 desktop ({name})")
    run([make_cmd, f"-j{JOBS}"], cwd=build_dir, env=env)

    log(f"Installing Qt5 desktop ({name})")
    run([make_cmd, "install"], cwd=build_dir, env=env)


def build_qt5_android(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    android_sdk: Path,
    android_ndk: Path,
    env: Dict[str, str]
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    make_cmd = find_make()
    ndk_host = android_ndk_host_tag()

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *QT_CONFIGURE_ANDROID_ARGS,
        "-android-ndk", str(android_ndk),
        "-android-sdk", str(android_sdk),
        "-android-ndk-host", ndk_host
    ]
    log(f"Configuring Qt5 android ({name}) NDK_HOST={ndk_host}")
    run(cmd, cwd=build_dir, env=env)

    log(f"Building Qt5 android ({name})")
    run([make_cmd, f"-j{JOBS}"], cwd=build_dir, env=env)

    log(f"Installing Qt5 android ({name})")
    run([make_cmd, "install"], cwd=build_dir, env=env)


# =============================================================================
# Main
# =============================================================================

def main() -> None:
    parser = argparse.ArgumentParser(
        prog="build_qt_unix.py",
        description="Build Qt 5.15/6.2/6.5/6.8 from KDE supermodule (desktop [UNIX] + android).",
    )
    parser.add_argument("repo_path", type=Path, help="Full path to Qt supermodule repository (https://invent.kde.org/qt/qt/qt5).")

    # Build selection
    parser.add_argument("--skip-desktop", action="store_true", help="Skip all desktop builds.")
    parser.add_argument("--skip-android", action="store_true", help="Skip all Android builds.")
    parser.add_argument("--skip-qt515", action="store_true", help="Skip Qt 5.15 completely.")
    parser.add_argument("--skip-qt62", action="store_true", help="Skip Qt 6.2 completely.")
    parser.add_argument("--skip-qt65", action="store_true", help="Skip Qt 6.5 completely.")
    parser.add_argument("--skip-qt68", action="store_true", help="Skip Qt 6.8 completely.")

    # Android paths
    parser.add_argument("--android-sdk", type=Path, default=None, help="Android SDK path (or env ANDROID_SDK).")
    parser.add_argument("--android-ndk", type=Path, default=None, help="Android NDK path (or env ANDROID_NDK).")

    # Patches
    parser.add_argument("--disable-qt515-android-patches", action="store_false", help="Disable Qt 5.15 Android patches.")

    args = parser.parse_args()

    # Tooling check
    for tool in REQUIRED_TOOLS:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")


    # # Setup ssh-agent
    # base_env = dict(os.environ)
    # agent: SshAgent = ensure_ssh_agent(base_env)
    # env = agent.env
    env = dict(os.environ)

    repo_path = args.repo_path.resolve()

    # Ensure super repo exists (clone if missing)
    ensure_super_repo(repo_path, env)
    # git_fetch_all(repo_path, env)

    # Derive sibling root
    sibling_root = repo_path.parent  # {repo_path}/..

    # Worktrees
    wt515 = sibling_root / WT_QT515_NAME
    wt62 = sibling_root / WT_QT62_NAME
    wt65 = sibling_root / WT_QT65_NAME
    wt68 = sibling_root / WT_QT68_NAME

    # Install roots
    inst515_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    inst62_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT62_LABEL}"
    inst65_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    inst68_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT68_LABEL}"
    inst515_android_root = Path(str(inst515_root) + QT_ANDROID_SUFFIX_DIRNAME)
    inst62_android_root = Path(str(inst62_root) + QT_ANDROID_SUFFIX_DIRNAME)
    inst65_android_root = Path(str(inst65_root) + QT_ANDROID_SUFFIX_DIRNAME)
    inst68_android_root = Path(str(inst68_root) + QT_ANDROID_SUFFIX_DIRNAME)

    # Build roots 
    bld515_root = repo_path / f"{BUILD_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    bld62_root = repo_path / f"{BUILD_QT_PREFIX_DIRNAME}{QT62_LABEL}"
    bld65_root = repo_path / f"{BUILD_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    bld68_root = repo_path / f"{BUILD_QT_PREFIX_DIRNAME}{QT68_LABEL}"
    bld515_android_root = Path(str(bld515_root) + QT_ANDROID_SUFFIX_DIRNAME)
    bld62_android_root = Path(str(bld62_root) + QT_ANDROID_SUFFIX_DIRNAME)
    bld65_android_root = Path(str(bld65_root) + QT_ANDROID_SUFFIX_DIRNAME)
    bld68_android_root = Path(str(bld68_root) + QT_ANDROID_SUFFIX_DIRNAME)

    # Create worktrees / init-repository
    if not args.skip_qt515:
        ensure_worktree(repo_path, wt515, QT515_SUPER_SHA, env)
        log(f"Initializing Qt 5.15 submodules")
        run_init_repository(wt515, QT5_MODULES_LIST, env)

    if not args.skip_qt62:
        ensure_worktree(repo_path, wt62, QT62_SUPER_SHA, env)
        log(f"Initializing Qt 6.2 submodules")
        run_init_repository(wt62, QT6_MODULES_LIST, env)

    if not args.skip_qt65:
        ensure_worktree(repo_path, wt65, QT65_SUPER_SHA, env)
        log(f"Initializing Qt 6.5 submodules")
        run_init_repository(wt65, QT6_MODULES_LIST, env)

    if not args.skip_qt68:
        ensure_worktree(repo_path, wt68, QT68_SUPER_SHA, env)
        log(f"Initializing Qt 6.8 submodules")
        run_init_repository(wt68, QT6_MODULES_LIST, env)

    # Patching Qt 5.15 Android
    if not args.disable_qt515_android_patches and not args.skip_qt515:
        apply_qt515_android_patches(wt515, env)

    # Android SDK/NDK (needed only if Android builds enabled)
    android_sdk = None
    android_ndk = None
    if not args.skip_android:
        android_sdk = args.android_sdk or Path(os.environ.get("ANDROID_SDK", ""))
        android_ndk = args.android_ndk or Path(os.environ.get("ANDROID_NDK", ""))
        if not str(android_sdk) or str(android_sdk) == ".":
            die("Android SDK path is not set. Use --android-sdk or env ANDROID_SDK.")
        if not str(android_ndk) or str(android_ndk) == ".":
            die("Android NDK path is not set. Use --android-ndk or env ANDROID_NDK.")
        android_sdk = android_sdk.resolve()
        android_ndk = android_ndk.resolve()

    # --- Qt 5.15 Desktop + Android -------------------------------------------
    if not args.skip_qt515:
        if not args.skip_desktop:
            build_qt5_desktop(
                name=QT515_LABEL,
                src=wt515,
                prefix=inst515_root,
                build_dir=bld515_root,
                env=env,
            )
        if not args.skip_android:
            build_qt5_android(
                name=f"{QT515_LABEL}{QT_ANDROID_SUFFIX}",
                src=wt515,
                prefix=inst515_android_root,
                build_dir=bld515_android_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                env=env,
            )

    # Build order: Qt6 Android requires Qt6 desktop host, so build Qt6 desktop first, then Qt6 android.

    # --- Qt 6.2 ---------------------------------------------------------------
    if not args.skip_qt62:
        if not args.skip_desktop:
            build_qt6_desktop(
                name=QT62_LABEL,
                src=wt62,
                prefix=inst62_root,
                build_dir=bld62_root,
                env=env,
            )
        if not args.skip_android:
            if not looks_like_qt6_installed(inst62_root):
                die("Qt 6.2 android build requires Qt 6.2 desktop host.")
            build_qt6_android(
                name=f"{QT62_LABEL}{QT_ANDROID_SUFFIX}",
                src=wt62,
                prefix=inst62_android_root,
                build_dir=bld62_android_root,
                host_prefix=inst62_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                env=env,
            )

    # --- Qt 6.5 ---------------------------------------------------------------
    if not args.skip_qt65:
        if not args.skip_desktop:
            build_qt6_desktop(
                name=QT65_LABEL,
                src=wt65,
                prefix=inst65_root,
                build_dir=bld65_root,
                env=env,
            )
        if not args.skip_android:
            if not looks_like_qt6_installed(inst65_root):
                die("Qt 6.5 android build requires Qt 6.5 desktop host.")
            build_qt6_android(
                name=f"{QT65_LABEL}",
                src=wt65,
                prefix=inst65_android_root,
                build_dir=bld65_android_root,
                host_prefix=inst65_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                env=env,
            )

    # --- Qt 6.8 ---------------------------------------------------------------
    if not args.skip_qt68:
        if not args.skip_desktop:
            build_qt6_desktop(
                name=QT68_LABEL,
                src=wt68,
                prefix=inst68_root,
                build_dir=bld68_root,
                env=env,
            )
        if not args.skip_android:
            if not looks_like_qt6_installed(inst68_root):
                die("Qt 6.8 android build requires Qt 6.8 desktop host.")
            build_qt6_android(
                name=f"{QT68_LABEL}{QT_ANDROID_SUFFIX}",
                src=wt68,
                prefix=inst68_android_root,
                build_dir=bld68_android_root,
                host_prefix=inst68_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                env=env,
            )

    log("Done.")


if __name__ == "__main__":
    main()

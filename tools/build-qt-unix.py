#!/usr/bin/env python3
# -*- coding: utf-8 -*-

from __future__ import annotations

import argparse
import os
import shlex
import subprocess
import sys
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple
from rich.console import Console

# --- Git ----------------------------------------------------------------------
QT_SUPER_REPO_HTTPS_URL: Final[str] = "https://invent.kde.org/qt/qt/qt5.git"
QT_SUPER_DIRNAME_DEFAULT: Final[str] = "qt5-kde-super"

QT515_SUPER_SHA: Final[str] = "b966a9ddb282501e772dd6aad66a7b8cb1d6559a"
# QT62_SUPER_SHA: Final[str] = "ddc22d5d868e82f1348523fa64f24d4df58e29b9"
QT65_SUPER_SHA: Final[str] = "a2204e70bed0f4dc57e4b2a60f63e88de0e48dc0"
QT68_SUPER_SHA: Final[str] = "5d18cb403cc6f0335570a693cf7cde9092eb2f2b"

QT515_LABEL: Final[str] = "5.15.18"
# QT62_LABEL: Final[str] = "6.2.13"
QT65_LABEL: Final[str] = "6.5.8"
QT68_LABEL: Final[str] = "6.8.3"
QT_ANDROID_SUFFIX: Final[str] = "-Android"

# --- Worktree directory names -------------------------------
WT_QT515_NAME: Final[str] = "qt-5.15"
# WT_QT62_NAME: Final[str] = "qt-6.2"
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
    "-release",
    "-opensource",
    "-confirm-license",
    "-widgets",
    "-nomake", "tests",
    "-nomake", "examples",
    "-no-use-gold-linker",
    "-no-openssl",
    "-no-ssl",
    "-no-feature-http",
    "-no-feature-sql",
    "-no-feature-sqlmodel",
    "-no-sql-mysql",
    "-no-sql-psql",
    "-no-sql-sqlite",
    # "-no-feature-textodfwriter",
    # "-no-feature-textmarkdownwriter",
    # "-no-feature-pdf",
    # "-no-feature-movie",
    # "-no-feature-printer",
    # "-no-feature-cups",
)
QT_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    "-sysconfdir", "/etc/xdg",
)
QT_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    "-device-option", "QMAKE_APPLE_DEVICE_ARCHS=arm64",
)
QT_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    "--disable-rpath",
    "-no-dbus",
)

# Qt 5.15
QT5_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    # "-v",
    *QT_CONFIGURE_BASE_ARGS,
    "-no-feature-ftp",
    "-recheck-all",
)
QT5_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_LINUX_ARGS,
)
QT5_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_MACOS_ARGS,
)
QT5_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    *QT5_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_ANDROID_ARGS,
    "-xplatform", "android-clang",
    "-no-qml-debug",
)

# Qt 6.x
QT6_CONFIGURE_BASE_ARGS: Final[Tuple[str, ...]] = (
    *QT_CONFIGURE_BASE_ARGS,
    "-no-feature-clangcpp",
    "-no-feature-clang",
)
QT6_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_LINUX_ARGS,
)
QT6_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_MACOS_ARGS,
)
QT6_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    *QT6_CONFIGURE_BASE_ARGS,
    *QT_CONFIGURE_ANDROID_ARGS,
    "-no-feature-qml-debug",
)

# --- Patches ------------------------------------------------------------------
BASE_DIR: Final[Path] = Path(__file__).resolve().parent
QT_PATCHES_DIR: Final[Path] = BASE_DIR / "qt-patches"
QT_ANDROID_515_PATCHES_DIR: Final[Path] = QT_PATCHES_DIR / f"qt-{QT515_LABEL}{QT_ANDROID_SUFFIX_DIRNAME}"
QT_ANDROID_515_PATCHES_DIR_QTBASE: Final[Path] = QT_ANDROID_515_PATCHES_DIR / "qtbase"
QT_ANDROID_515_PATCHES_DIR_QTDECL: Final[Path] = QT_ANDROID_515_PATCHES_DIR / "qtdeclarative"
QT_68_PATCHES_DIR: Final[Path] = QT_PATCHES_DIR / f"qt-{QT68_LABEL}"
QT_68_PATCHES_DIR_QTMULT: Final[Path] = QT_68_PATCHES_DIR / "qtmultimedia"
PATCH_FILE_EXTS: Final[Tuple[str, ...]] = (".patch", ".diff")

# --- Java version requirements ------------------------------------------------
JAVA_VERSION_QT5: Final[int] = 11
JAVA_VERSION_QT6: Final[int] = 17

# --- Well-known JAVA_HOME locations -------------------------------------------
# Homebrew on macOS
MACOS_JDK_PATHS: Final[Dict[int, Tuple[str, ...]]] = {
    11: (
        "/opt/homebrew/opt/openjdk@11/libexec/openjdk.jdk/Contents/Home",  # ARM
        "/usr/local/opt/openjdk@11/libexec/openjdk.jdk/Contents/Home",    # Intel
    ),
    17: (
        "/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home",
        "/usr/local/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home",
    ),
}
# Typical Linux locations
LINUX_JDK_PATHS: Final[Dict[int, Tuple[str, ...]]] = {
    11: (
        "/usr/lib/jvm/java-11-openjdk-amd64",
        "/usr/lib/jvm/java-11-openjdk",
        "/usr/lib/jvm/java-11",
    ),
    17: (
        "/usr/lib/jvm/java-17-openjdk-amd64",
        "/usr/lib/jvm/java-17-openjdk",
        "/usr/lib/jvm/java-17",
    ),
}

# --- Required tools -----------------------------------------------------------
REQUIRED_TOOLS: Tuple[str, ...] = ("git", "perl", "cmake", "ninja")
JOBS = os.cpu_count() or 1

# =============================================================================
# Logging
# =============================================================================

console = Console(stderr=True)
def log(msg: str) -> None:
    console.print("[green][LOG (qtbuild)][/green] " + msg)

def warn(msg: str) -> None:
    console.print("[yellow][WARN (qtbuild)][/yellow] " + msg)

def die(msg: str, code: int = 1) -> None:
    console.print("[red][ERROR (qtbuild)][/red] " + msg)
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
# Platform helpers
# =============================================================================

def is_linux() -> bool:
    return sys.platform.startswith("linux")

def is_macos() -> bool:
    return sys.platform == "darwin"

def find_make() -> str:
    for candidate in ("make", "gmake"):
        p = which(candidate)
        if p:
            return p
    die("Neither make nor gmake found in PATH.")
    return "make"


# =============================================================================
# Environment setup (Android SDK/NDK, JAVA_HOME, PATH)
# =============================================================================

def android_ndk_host_tag(ndk_path: Path) -> str:
    prebuilt_base = ndk_path / "toolchains" / "llvm" / "prebuilt"
    if not prebuilt_base.is_dir():
        die(f"{prebuilt_base} must be an existing directory")

    for candidate in prebuilt_base.iterdir():
        if candidate.is_dir() and (
            (is_linux() and candidate.name.startswith("linux")) or
            (is_macos() and candidate.name.startswith("darwin"))
        ):
            return candidate.name
    die(f"{prebuilt_base} must contain a directory with a suitable NDK host tag")

    return "unknown"  # unreachable

def resolve_android_sdk(cli_value: Optional[Path]) -> Path:
    if cli_value is not None:
        return cli_value.resolve()
    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT"):
        val = os.environ.get(var, "").strip()
        if val:
            log(f"Using {var}={val}")
            return Path(val).resolve()
    die(
        "Android SDK path is not set. "
        "Use --android-sdk or set ANDROID_HOME / ANDROID_SDK / ANDROID_SDK_ROOT."
    )
    return Path()  # unreachable


def resolve_android_ndk(cli_value: Optional[Path]) -> Path:
    if cli_value is not None:
        return cli_value.resolve()
    val = os.environ.get("ANDROID_NDK", "").strip()
    if val:
        log(f"Using ANDROID_NDK={val}")
        return Path(val).resolve()
    die("Android NDK path is not set. Use --android-ndk or set ANDROID_NDK.")
    return Path()  # unreachable


def find_java_home(version: int, cli_value: Optional[Path] = None) -> Path:
    """Find JAVA_HOME for a given major version.

    Priority:
      1. CLI --java-home-11 / --java-home-17
      2. macOS: /usr/libexec/java_home -v <version> (if available)
      3. Well-known Homebrew / Linux paths
      4. Existing JAVA_HOME env variable (if it matches the required version)
    """
    # 1. Explicit CLI
    if cli_value is not None:
        p = cli_value.resolve()
        if not (p / "bin" / "java").exists():
            die(f"--java-home-{version} points to {p} but bin/java not found there.")
        return p

    # 2. macOS java_home helper
    if is_macos():
        try:
            out = subprocess.run(
                ["/usr/libexec/java_home", "-v", str(version)],
                capture_output=True, text=True, check=True,
            )
            p = Path(out.stdout.strip())
            if p.exists() and (p / "bin" / "java").exists():
                log(f"java_home utility found JDK {version}: {p}")
                return p
        except (subprocess.CalledProcessError, FileNotFoundError):
            pass

    # 3. Well-known paths
    candidates: Tuple[str, ...] = ()
    if is_macos():
        candidates = MACOS_JDK_PATHS.get(version, ())
    elif is_linux():
        candidates = LINUX_JDK_PATHS.get(version, ())

    for c in candidates:
        p = Path(c)
        if p.exists() and (p / "bin" / "java").exists():
            log(f"Found JDK {version} at well-known path: {p}")
            return p

    # 4. Fallback: current JAVA_HOME if it has the right version
    current = os.environ.get("JAVA_HOME", "").strip()
    if current:
        p = Path(current).resolve()
        java_bin = p / "bin" / "java"
        if java_bin.exists():
            try:
                out = subprocess.run(
                    [str(java_bin), "-version"],
                    capture_output=True, text=True, check=True,
                )
                ver_line = out.stderr.splitlines()[0] if out.stderr else ""
                if f'"{version}.' in ver_line or f'"{version}"' in ver_line:
                    log(f"Existing JAVA_HOME matches version {version}: {p}")
                    return p
            except (subprocess.CalledProcessError, FileNotFoundError, IndexError):
                pass

    die(
        f"Could not find Java (OpenJDK) {version}. "
        f"Install it and set --java-home-{version} or ensure it is discoverable."
    )
    return Path()

def make_android_env(
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
) -> Dict[str, str]:
    if not android_sdk.is_dir():
        die(f"Android SDK directory does not exist: {android_sdk}")
    if not android_ndk.is_dir():
        die(f"Android NDK directory does not exist: {android_ndk}")

    env = dict(os.environ)  # fresh snapshot every time

    # --- SDK / NDK variables --------------------------------------------------
    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT"):
        env[var] = str(android_sdk)
    env["ANDROID_NDK"] = str(android_ndk)

    # --- JAVA_HOME ------------------------------------------------------------
    env["JAVA_HOME"] = str(java_home)

    # --- PATH -----------------------------------------------------------------
    extra_dirs: List[str] = []

    jbin = java_home / "bin"
    if jbin.is_dir():
        extra_dirs.append(str(jbin))
    else:
        die(f"Java binaries do not exist: {jbin}")

    cmdline = android_sdk / "cmdline-tools" / "latest" / "bin"
    if cmdline.is_dir():
        extra_dirs.append(str(cmdline))
    else:
        warn(f"Android cmdline-tools not found: {cmdline}")

    ptools = android_sdk / "platform-tools"
    if ptools.is_dir():
        extra_dirs.append(str(ptools))
    else:
        warn(f"Android platform-tools not found: {ptools}")

    host_tag = android_ndk_host_tag(android_ndk)
    toolchain_bin = android_ndk / "toolchains" / "llvm" / "prebuilt" / host_tag / "bin"
    if toolchain_bin.is_dir():
        extra_dirs.append(str(toolchain_bin))
    else:
        die(f"NDK toolchain bin not found: {toolchain_bin}")

    original_path = os.environ.get("PATH", "")
    env["PATH"] = os.pathsep.join([*extra_dirs, original_path])

    return env


def log_android_env(env: Dict[str, str], build_name: str) -> None:
    separator = "=" * 72
    console.print(f"\n[bold cyan]{separator}[/bold cyan]")
    console.print(f"[bold cyan]  Android build environment: {build_name}[/bold cyan]")
    console.print(f"[bold cyan]{separator}[/bold cyan]")

    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT",
                "ANDROID_NDK", "JAVA_HOME"):
        val = env.get(var, "[not set]")
        console.print(f"  [bold white]{var:<24}[/bold white] = {val}")

    console.print()
    console.print("  [bold white]PATH (effective order):[/bold white]")
    for i, entry in enumerate(env.get("PATH", "").split(os.pathsep), 1):
        # Only show the first entries (our additions) + one "..." for the rest
        if i <= 6:
            marker = "[green]>>>[/green] " if i <= 4 else "    "
            console.print(f"    {marker}{entry}")
        elif i == 7:
            remaining = len(env.get("PATH", "").split(os.pathsep)) - 6
            console.print(f"        ... ({remaining} more entries from original PATH)")
            break

    console.print(f"[bold cyan]{separator}[/bold cyan]\n")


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
    if init_repo.exists():
        cmd = [str(init_repo), f"--module-subset={subset_str}", "-f"]
    elif init_repo_pl.exists():
        cmd = ["perl", str(init_repo_pl), f"--module-subset={subset_str}", "-f"]
    else:
        die(f"init-repository not found in {src}")
    run(cmd, cwd=src)


# =============================================================================
# Patching
# =============================================================================

def patch_files_in(dir_path: Path) -> List[Path]:
    if not dir_path.exists():
        return []
    return sorted([p for p in dir_path.iterdir() if p.is_file() and p.suffix in PATCH_FILE_EXTS])


def git_apply_patch(module_dir: Path, patch_file: Path) -> bool:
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

def clear_qt515_android_patches(before_applying: bool, worktree: Path) -> None:
    log(f"Cleaning up directories that are being patched (for Qt 5.15 Android).")
    qtbase_dir = worktree / "qtbase"
    qtdecl_dir = worktree / "qtdeclarative"
    if not qtbase_dir.exists() or not qtdecl_dir.exists():
        message = "Can't apply patches." if before_applying else "Can't clear patches."
        die(f"qtbase/qtdeclarative missing. {message}")

    subprocess.run(["git", "-C", str(qtbase_dir), "reset", "--hard", "HEAD"], check=True)
    subprocess.run(["git", "-C", str(qtdecl_dir), "reset", "--hard", "HEAD"], check=True)

def apply_qt515_android_patches(worktree: Path) -> None:
    clear_qt515_android_patches(True, worktree)

    base_patches = patch_files_in(QT_ANDROID_515_PATCHES_DIR_QTBASE)
    decl_patches = patch_files_in(QT_ANDROID_515_PATCHES_DIR_QTDECL)
    qtbase_dir = worktree / "qtbase"
    qtdecl_dir = worktree / "qtdeclarative"

    if base_patches or decl_patches:
        log(f"Applying Qt 5.15 Android patches (structured) from: {QT_ANDROID_515_PATCHES_DIR}")
        for pf in base_patches:
            if git_apply_patch(qtbase_dir, pf):
                log(f"[applied] {pf.name} -> qtbase");
            else:
                die(f"Patch does not apply to qtbase: {pf}")

        for pf in decl_patches:
            if git_apply_patch(qtdecl_dir, pf):
                log(f"[applied] {pf.name} -> qtdeclarative");
            else:
                die(f"Patch does not apply to qtdeclarative: {pf}")

    else:
        warn(f"No patch files found in: {QT_ANDROID_515_PATCHES_DIR}")
        return

def clear_qt68_patches(before_applying: bool, worktree: Path) -> None:
    log(f"Cleaning up directories that are being patched (for Qt 6.8 Android).")
    qtmultimedia_dir = worktree / "qtmultimedia"
    if not qtmultimedia_dir.exists():
        message = "Can't apply patches." if before_applying else "Can't clear patches."
        die(f"qtmultimedia missing. {message}")

    subprocess.run(["git", "-C", str(qtmultimedia_dir), "reset", "--hard", "HEAD"], check=True)

def apply_qt68_patches(worktree: Path) -> None:
    clear_qt68_patches(True, worktree)

    mult_patches = patch_files_in(QT_68_PATCHES_DIR_QTMULT)
    qtmult_dir = worktree / "qtmultimedia"

    if mult_patches:
        log(f"Applying Qt 6.8 Android patches (structured) from: {QT_68_PATCHES_DIR}")
        for pf in mult_patches:
            if git_apply_patch(qtmult_dir, pf):
                log(f"[applied] {pf.name} -> qtmultimedia");
            else:
                die(f"Patch does not apply to qtmultimedia: {pf}")

    else:
        warn(f"No patch files found in: {QT_68_PATCHES_DIR}")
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
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    configure_args = QT6_CONFIGURE_LINUX_ARGS if is_linux() else QT6_CONFIGURE_MACOS_ARGS

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *configure_args,
    ]
    log(f"Configuring Qt6 desktop ({name})")
    run(cmd, cwd=build_dir)

    log(f"Building Qt6 desktop ({name})")
    run(["cmake", "--build", ".", "--parallel", str(JOBS)], cwd=build_dir)

    log(f"Installing Qt6 desktop ({name})")
    run(["cmake", "--install", "."], cwd=build_dir)


def build_qt6_android(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    host_prefix: Path,
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
) -> None:
    env = make_android_env(android_sdk, android_ndk, java_home)
    log_android_env(env, name)

    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        "-qt-host-path", str(host_prefix),
        "-android-sdk", str(android_sdk),
        "-android-ndk", str(android_ndk),
        *QT6_CONFIGURE_ANDROID_ARGS,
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
) -> None:
    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    make_cmd = find_make()
    configure_args = QT5_CONFIGURE_LINUX_ARGS if is_linux() else QT5_CONFIGURE_MACOS_ARGS

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *configure_args
    ]
    log(f"Configuring Qt5 desktop ({name})")
    run(cmd, cwd=build_dir)

    log(f"Building Qt5 desktop ({name})")
    run([make_cmd, f"-j{JOBS}"], cwd=build_dir)

    log(f"Installing Qt5 desktop ({name})")
    run([make_cmd, "install"], cwd=build_dir)


def build_qt5_android(
    name: str,
    src: Path,
    prefix: Path,
    build_dir: Path,
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
) -> None:
    env = make_android_env(android_sdk, android_ndk, java_home)
    log_android_env(env, name)

    configure = find_configure(src)
    build_dir.mkdir(parents=True, exist_ok=True)
    make_cmd = find_make()
    ndk_host = android_ndk_host_tag(android_ndk)

    cmd = [
        str(configure),
        "-prefix", str(prefix),
        *QT5_CONFIGURE_ANDROID_ARGS,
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
    # parser.add_argument("--skip-qt62", action="store_true", help="Skip Qt 6.2 completely.")
    parser.add_argument("--skip-qt65", action="store_true", help="Skip Qt 6.5 completely.")
    parser.add_argument("--skip-qt68", action="store_true", help="Skip Qt 6.8 completely.")

    # Android paths
    parser.add_argument("--android-sdk", type=Path, default=None, help="Android SDK path (or env ANDROID_HOME [or ANDROID_SDK/ANDROID_SDK_ROOT]).")
    parser.add_argument("--android-ndk", type=Path, default=None, help="Android NDK path (or env ANDROID_NDK).")

    # Java
    parser.add_argument("--java-home-11", type=Path, default=None, dest="java_home_11",
                        help="JAVA_HOME for OpenJDK 11 (used for Qt 5.15).")
    parser.add_argument("--java-home-17", type=Path, default=None, dest="java_home_17",
                        help="JAVA_HOME for OpenJDK 17 (used for Qt 6.x).")

    # Patches
    parser.add_argument("--disable-qt515-android-patches", action="store_true", help="Disable Qt 5.15 Android patches.")
    parser.add_argument("--disable-qt68-patches", action="store_true", help="Disable Qt 6.8 patches.")

    args = parser.parse_args()

    # Tooling check
    for tool in REQUIRED_TOOLS:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

    # Android SDK/NDK (resolve early so we fail fast)
    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    if not args.skip_android:
        android_sdk = resolve_android_sdk(args.android_sdk)
        android_ndk = resolve_android_ndk(args.android_ndk)

    # Java (resolve early so we fail fast)
    need_java11 = not args.skip_qt515 and not args.skip_android
    need_java17 = (
        not args.skip_android
        and not (args.skip_qt62 and args.skip_qt65 and args.skip_qt68)
    )
    java11_home: Optional[Path] = find_java_home(JAVA_VERSION_QT5, args.java_home_11) if need_java11 else None
    java17_home: Optional[Path] = find_java_home(JAVA_VERSION_QT6, args.java_home_17) if need_java17 else None

    repo_path = args.repo_path.resolve()

    # Ensure super repo exists (clone if missing)
    ensure_super_repo(repo_path)

    # Derive sibling root
    sibling_root = repo_path.parent  # {repo_path}/..

    # Worktrees
    wt515 = sibling_root / WT_QT515_NAME
    # wt62 = sibling_root / WT_QT62_NAME
    wt65 = sibling_root / WT_QT65_NAME
    wt68 = sibling_root / WT_QT68_NAME

    # Install roots
    inst515_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    # inst62_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT62_LABEL}"
    inst65_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    inst68_root = sibling_root / f"{INSTALL_QT_PREFIX_DIRNAME}{QT68_LABEL}"
    inst515_android_root = Path(str(inst515_root) + QT_ANDROID_SUFFIX_DIRNAME)
    # inst62_android_root = Path(str(inst62_root) + QT_ANDROID_SUFFIX_DIRNAME)
    inst65_android_root = Path(str(inst65_root) + QT_ANDROID_SUFFIX_DIRNAME)
    inst68_android_root = Path(str(inst68_root) + QT_ANDROID_SUFFIX_DIRNAME)

    # Build roots 
    bld515_root = wt515 / f"{BUILD_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    # bld62_root = wt62 / f"{BUILD_QT_PREFIX_DIRNAME}{QT62_LABEL}"
    bld65_root = wt65 / f"{BUILD_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    bld68_root = wt68 / f"{BUILD_QT_PREFIX_DIRNAME}{QT68_LABEL}"
    bld515_android_root = Path(str(bld515_root) + QT_ANDROID_SUFFIX_DIRNAME)
    # bld62_android_root = Path(str(bld62_root) + QT_ANDROID_SUFFIX_DIRNAME)
    bld65_android_root = Path(str(bld65_root) + QT_ANDROID_SUFFIX_DIRNAME)
    bld68_android_root = Path(str(bld68_root) + QT_ANDROID_SUFFIX_DIRNAME)

    # Create worktrees / init-repository
    if not args.skip_qt515:
        ensure_worktree(repo_path, wt515, QT515_SUPER_SHA)
        clear_qt515_android_patches(False, wt515)
        log(f"Initializing Qt 5.15 submodules")
        run_init_repository(wt515, QT5_MODULES_LIST)

    # if not args.skip_qt62:
    #     ensure_worktree(repo_path, wt62, QT62_SUPER_SHA)
    #     log(f"Initializing Qt 6.2 submodules")
    #     run_init_repository(wt62, QT6_MODULES_LIST)

    if not args.skip_qt65:
        ensure_worktree(repo_path, wt65, QT65_SUPER_SHA)
        log(f"Initializing Qt 6.5 submodules")
        run_init_repository(wt65, QT6_MODULES_LIST)

    if not args.skip_qt68:
        ensure_worktree(repo_path, wt68, QT68_SUPER_SHA)
        clear_qt68_patches(False, wt68)
        log(f"Initializing Qt 6.8 submodules")
        run_init_repository(wt68, QT6_MODULES_LIST)

    # --- Qt 5.15 Desktop + Android -------------------------------------------
    if not args.skip_qt515:
        if not args.skip_desktop:
            build_qt5_desktop(
                name=QT515_LABEL,
                src=wt515,
                prefix=inst515_root,
                build_dir=bld515_root,
            )
        if not args.skip_android:
            # Patching Qt 5.15 Android
            if not args.disable_qt515_android_patches:
                apply_qt515_android_patches(wt515)
            build_qt5_android(
                name=f"{QT515_LABEL}{QT_ANDROID_SUFFIX}",
                src=wt515,
                prefix=inst515_android_root,
                build_dir=bld515_android_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                java_home=java11_home,  # type: ignore[arg-type]
            )

    # Build order: Qt6 Android requires Qt6 desktop host, so build Qt6 desktop first, then Qt6 android.

    # # --- Qt 6.2 ---------------------------------------------------------------
    # if not args.skip_qt62:
    #     if not args.skip_desktop:
    #         build_qt6_desktop(
    #             name=QT62_LABEL,
    #             src=wt62,
    #             prefix=inst62_root,
    #             build_dir=bld62_root,
    #         )
    #     if not args.skip_android:
    #         if not looks_like_qt6_installed(inst62_root):
    #             die("Qt 6.2 android build requires Qt 6.2 desktop host.")
    #         build_qt6_android(
    #             name=f"{QT62_LABEL}{QT_ANDROID_SUFFIX}",
    #             src=wt62,
    #             prefix=inst62_android_root,
    #             build_dir=bld62_android_root,
    #             host_prefix=inst62_root,
    #             android_sdk=android_sdk,  # type: ignore[arg-type]
    #             android_ndk=android_ndk,  # type: ignore[arg-type]
    #             java_home=java17_home,  # type: ignore[arg-type]
    #         )

    # --- Qt 6.5 ---------------------------------------------------------------
    if not args.skip_qt65:
        if not args.skip_desktop:
            build_qt6_desktop(
                name=QT65_LABEL,
                src=wt65,
                prefix=inst65_root,
                build_dir=bld65_root,
            )
        if not args.skip_android:
            if not looks_like_qt6_installed(inst65_root):
                die("Qt 6.5 android build requires Qt 6.5 desktop host.")
            build_qt6_android(
                name=f"{QT65_LABEL}{QT_ANDROID_SUFFIX}",
                src=wt65,
                prefix=inst65_android_root,
                build_dir=bld65_android_root,
                host_prefix=inst65_root,
                android_sdk=android_sdk,  # type: ignore[arg-type]
                android_ndk=android_ndk,  # type: ignore[arg-type]
                java_home=java17_home,  # type: ignore[arg-type]
            )

    # --- Qt 6.8 ---------------------------------------------------------------
    if not args.skip_qt68:
        if not args.disable_qt68_patches:
            apply_qt68_patches(wt68)

        if not args.skip_desktop:
            build_qt6_desktop(
                name=QT68_LABEL,
                src=wt68,
                prefix=inst68_root,
                build_dir=bld68_root,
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
                java_home=java17_home,  # type: ignore[arg-type]
            )

    log("Done.")


if __name__ == "__main__":
    main()
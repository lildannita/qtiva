#!/usr/bin/env python3
# -*- coding: utf-8 -*-

from __future__ import annotations

import argparse
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Dict, Final, List, Optional, Tuple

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

# --- Worktree directory names -------------------------------
WT_QT515_NAME: Final[str] = "qt-5.15"
# WT_QT62_NAME: Final[str] = "qt-6.2"
WT_QT65_NAME: Final[str] = "qt-6.5"
WT_QT68_NAME: Final[str] = "qt-6.8"

# --- Build & Install roots (relative to repo_path/..) ------------------------
BUILD_QT_PREFIX_DIRNAME: Final[str] = "build-qt-"
BUILD_QT_ANDROID_SUFFIX_DIRNAME: Final[str] = "-Android"
INSTALL_QT_PREFIX_DIRNAME: Final[str] = "Qt-"
INSTALL_QT_ANDROID_SUFFIX_DIRNAME: Final[str] = "-Android"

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
    # Just in case:
    "-skip", "qtwebengine",
    "-skip", "qtwebview",
    "-skip", "qtdoc",
)
QT_CONFIGURE_LINUX_ARGS: Final[Tuple[str, ...]] = (
    "-sysconfdir", "/etc/xdg",
)
QT_CONFIGURE_MACOS_ARGS: Final[Tuple[str, ...]] = (
    "-no-feature-securetransport",
    "-device-option", "QMAKE_APPLE_DEVICE_ARCHS=arm64",
)
QT_CONFIGURE_ANDROID_ARGS: Final[Tuple[str, ...]] = (
    "--disable-rpath",
    "-no-dbus",
)
# TODO: for Windows use `-no-feature-schannel`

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

# --- macOS Xcode developer directory ------------------------------------------
XCODE_FULL_DEVELOPER_DIR: Final[str] = "/Applications/Xcode.app/Contents/Developer"
XCODE_CLT_DEVELOPER_DIR: Final[str] = "/Library/Developer/CommandLineTools"

# =============================================================================
# Logging
# =============================================================================

def info(msg: str) -> None:
    print(msg, file=sys.stderr)

def log(msg: str) -> None:
    info(f"[LOG (qtbuild)] {msg}")

def warn(msg: str) -> None:
    info(f"[WARN (qtbuild)] {msg}")

def die(msg: str, code: int = 1) -> None:
    info(f"[ERROR (qtbuild)] {msg}")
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
# macOS Xcode developer directory management
# =============================================================================

def xcode_get_current_developer_dir() -> Optional[str]:
    if not is_macos():
        return None
    try:
        p = subprocess.run(
            ["xcode-select", "-p"],
            capture_output=True, text=True, check=True,
        )
        return p.stdout.strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        return None


def xcode_is_full_xcode(developer_dir: Optional[str]) -> bool:
    if developer_dir is None:
        return False
    # Full Xcode: /Applications/Xcode.app/Contents/Developer (or similar .app path)
    return developer_dir.endswith("/Contents/Developer") and "/Xcode" in developer_dir


def xcode_full_xcode_exists() -> bool:
    return Path(XCODE_FULL_DEVELOPER_DIR).is_dir()


def xcode_switch_to(developer_dir: str) -> None:
    log(f"Switching Xcode developer directory to: {developer_dir}")
    try:
        subprocess.run(
            ["sudo", "xcode-select", "--switch", developer_dir],
            check=True,
        )
    except subprocess.CalledProcessError as e:
        die(
            f"Failed to switch Xcode developer directory to {developer_dir} "
            f"(exit={e.returncode}).  Make sure you have sudo privileges."
        )


def xcode_restore(original_dir: Optional[str]) -> None:
    if not is_macos() or original_dir is None:
        return

    current = xcode_get_current_developer_dir()
    if current == original_dir:
        return  # nothing to restore

    log(f"Restoring original Xcode developer directory: {original_dir}")
    xcode_switch_to(original_dir)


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
    info(f"\n{separator}")
    info(f"  Android build environment: {build_name}")
    info(separator)

    for var in ("ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT",
                "ANDROID_NDK", "JAVA_HOME"):
        val = env.get(var, "[not set]")
        info(f"  {var:<24} = {val}")

    info("\n  PATH (effective order):")
    for i, entry in enumerate(env.get("PATH", "").split(os.pathsep), 1):
        # Only show the first entries (our additions) + one "..." for the rest
        if i <= 6:
            marker = ">>> " if i <= 4 else "    "
            info(f"    {marker}{entry}")
        elif i == 7:
            remaining = len(env.get("PATH", "").split(os.pathsep)) - 6
            info(f"        ... ({remaining} more entries from original PATH)")
            break

    info(f"{separator}\n")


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


def reset_all_submodules(worktree: Path) -> None:
    log(f"Resetting all submodules in {worktree.name}")
    subprocess.run(
        ["git", "-C", str(worktree), "submodule", "foreach", "git", "reset", "--hard", "HEAD"],
        check=True,
    )


def apply_patches(src: Path, prefix: Path) -> None:
    patch_set_dir = QT_PATCHES_DIR / prefix.name
    if not patch_set_dir.is_dir():
        return

    # Discover modules with patches
    for module_dir in sorted(patch_set_dir.iterdir()):
        if not module_dir.is_dir():
            continue
        patches = patch_files_in(module_dir)
        if not patches:
            continue

        target_dir = src / module_dir.name
        if not target_dir.exists():
            die(f"Module directory missing, can't apply patches: {target_dir}")

        log(f"Applying patches for [{prefix.name}] -> {module_dir.name}")
        for pf in patches:
            if git_apply_patch(target_dir, pf):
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


def looks_like_qt6_installed(prefix: Path) -> bool:
    return (prefix / "bin" / "qtpaths").exists() or (prefix / "bin" / "qtpaths6").exists()


def find_configure(src: Path) -> Path:
    configure = src / "configure"
    if not configure.exists():
        die(f"configure not found: {configure}")
    return configure    


def build_qt6_desktop(
    src: Path,
    prefix: Path,
    build_dir: Path,
    clean_build_dir: bool,
) -> None:
    apply_patches(src, prefix)
    
    name = prefix.name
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

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


def build_qt6_android(
    src: Path,
    prefix: Path,
    build_dir: Path,
    host_prefix: Path,
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
    clean_build_dir: bool,
) -> None:
    apply_patches(src, prefix)

    name = prefix.name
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

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


def build_qt5_desktop(
    src: Path,
    prefix: Path,
    build_dir: Path,
    clean_build_dir: bool,
) -> None:
    apply_patches(src, prefix)

    name = prefix.name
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

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


def build_qt5_android(
    src: Path,
    prefix: Path,
    build_dir: Path,
    android_sdk: Path,
    android_ndk: Path,
    java_home: Path,
    clean_build_dir: bool,
) -> None:
    apply_patches(src, prefix)

    name = prefix.name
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

    reset_all_submodules(src)
    clean_build_directory(build_dir, clean_build_dir)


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

    # Cleanup
    parser.add_argument("--clean-build-dirs", action="store_true",
                        help="Remove build directories after successful installation.")

    args = parser.parse_args()

    # Tooling check
    for tool in REQUIRED_TOOLS:
        if not which(tool):
            die(f"Required tool not found in PATH: {tool}")

    # macOS: save original Xcode developer directory so we can restore it later
    original_xcode_dir: Optional[str] = xcode_get_current_developer_dir()
    xcode_switched = False

    if is_macos():
        if original_xcode_dir is not None:
            log(f"Current Xcode developer directory: {original_xcode_dir}")

        # Try to switch to full Xcode right away (preferred for ALL Qt versions).
        if not xcode_is_full_xcode(original_xcode_dir):
            if xcode_full_xcode_exists():
                xcode_switch_to(XCODE_FULL_DEVELOPER_DIR)
                xcode_switched = True
                log("Switched to full Xcode (preferred for all Qt builds).")
            else:
                # Full Xcode is not installed.
                # Qt 5.15 and 6.5 can still build with CLT — just warn.
                # Qt 6.8 absolutely requires full Xcode — die.
                if not args.skip_qt68:
                    die(
                        "Qt 6.8 requires full Xcode, but /Applications/Xcode.app was not found.\n"
                        "Alternatively, pass --skip-qt68 to skip the Qt 6.8 build."
                    )
                warn(
                    "Full Xcode is not installed - using Command Line Tools.\n"
                    "  This is acceptable for Qt 5.15 and 6.5, but Qt 6.8 would require full Xcode."
                )

    # Android SDK/NDK (resolve early so we fail fast)
    android_sdk: Optional[Path] = None
    android_ndk: Optional[Path] = None
    if not args.skip_android:
        android_sdk = resolve_android_sdk(args.android_sdk)
        android_ndk = resolve_android_ndk(args.android_ndk)

    # Java (resolve early so we fail fast)
    need_java11 = not args.skip_qt515 and not args.skip_android
    need_java17 = not args.skip_android and not (args.skip_qt65 and args.skip_qt68)
    # need_java17 = (
    #     not args.skip_android
    #     and not (args.skip_qt62 and args.skip_qt65 and args.skip_qt68)
    # )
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
    inst515_android_root = Path(str(inst515_root) + INSTALL_QT_ANDROID_SUFFIX_DIRNAME)
    # inst62_android_root = Path(str(inst62_root) + INSTALL_QT_ANDROID_SUFFIX_DIRNAME)
    inst65_android_root = Path(str(inst65_root) + INSTALL_QT_ANDROID_SUFFIX_DIRNAME)
    inst68_android_root = Path(str(inst68_root) + INSTALL_QT_ANDROID_SUFFIX_DIRNAME)

    # Build roots 
    bld515_root = wt515 / f"{BUILD_QT_PREFIX_DIRNAME}{QT515_LABEL}"
    # bld62_root = wt62 / f"{BUILD_QT_PREFIX_DIRNAME}{QT62_LABEL}"
    bld65_root = wt65 / f"{BUILD_QT_PREFIX_DIRNAME}{QT65_LABEL}"
    bld68_root = wt68 / f"{BUILD_QT_PREFIX_DIRNAME}{QT68_LABEL}"
    bld515_android_root = Path(str(bld515_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)
    # bld62_android_root = Path(str(bld62_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)
    bld65_android_root = Path(str(bld65_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)
    bld68_android_root = Path(str(bld68_root) + BUILD_QT_ANDROID_SUFFIX_DIRNAME)

    # Create worktrees / init-repository
    if not args.skip_qt515:
        ensure_worktree(repo_path, wt515, QT515_SUPER_SHA)
        reset_all_submodules(wt515)
        log(f"Initializing Qt 5.15 submodules")
        run_init_repository(wt515, QT5_MODULES_LIST)

    # if not args.skip_qt62:
    #     ensure_worktree(repo_path, wt62, QT62_SUPER_SHA)
    #     reset_all_submodules(wt62)
    #     log(f"Initializing Qt 6.2 submodules")
    #     run_init_repository(wt62, QT6_MODULES_LIST)

    if not args.skip_qt65:
        ensure_worktree(repo_path, wt65, QT65_SUPER_SHA)
        reset_all_submodules(wt65)
        log(f"Initializing Qt 6.5 submodules")
        run_init_repository(wt65, QT6_MODULES_LIST)

    if not args.skip_qt68:
        ensure_worktree(repo_path, wt68, QT68_SUPER_SHA)
        reset_all_submodules(wt68)
        log(f"Initializing Qt 6.8 submodules")
        run_init_repository(wt68, QT6_MODULES_LIST)

    try:
        # --- Qt 5.15 Desktop + Android -------------------------------------------
        if not args.skip_qt515:
            if not args.skip_desktop:
                build_qt5_desktop(
                    src=wt515,
                    prefix=inst515_root,
                    build_dir=bld515_root,
                    clean_build_dir=args.clean_build_dirs,
                )
            if not args.skip_android:
                build_qt5_android(
                    src=wt515,
                    prefix=inst515_android_root,
                    build_dir=bld515_android_root,
                    android_sdk=android_sdk,  # type: ignore[arg-type]
                    android_ndk=android_ndk,  # type: ignore[arg-type]
                    java_home=java11_home,  # type: ignore[arg-type]
                    clean_build_dir=args.clean_build_dirs,
                )

        # Build order: Qt6 Android requires Qt6 desktop host, so build Qt6 desktop first, then Qt6 android.

        # # --- Qt 6.2 ---------------------------------------------------------------
        # if not args.skip_qt62:
        #     if not args.skip_desktop:
        #         build_qt6_desktop(
        #             src=wt62,
        #             prefix=inst62_root,
        #             build_dir=bld62_root,
        #         )
        #     if not args.skip_android:
        #         if not looks_like_qt6_installed(inst62_root):
        #             die("Qt 6.2 android build requires Qt 6.2 desktop host.")
        #         build_qt6_android(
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
                    src=wt65,
                    prefix=inst65_root,
                    build_dir=bld65_root,
                    clean_build_dir=args.clean_build_dirs,
                )
            if not args.skip_android:
                if not looks_like_qt6_installed(inst65_root):
                    die("Qt 6.5 android build requires Qt 6.5 desktop host.")
                build_qt6_android(
                    src=wt65,
                    prefix=inst65_android_root,
                    build_dir=bld65_android_root,
                    host_prefix=inst65_root,
                    android_sdk=android_sdk,  # type: ignore[arg-type]
                    android_ndk=android_ndk,  # type: ignore[arg-type]
                    java_home=java17_home,  # type: ignore[arg-type]
                    clean_build_dir=args.clean_build_dirs,
                )

        # --- Qt 6.8 ---------------------------------------------------------------
        if not args.skip_qt68:
            if not args.skip_desktop:
                build_qt6_desktop(
                    src=wt68,
                    prefix=inst68_root,
                    build_dir=bld68_root,
                    clean_build_dir=args.clean_build_dirs,
                )
            if not args.skip_android:
                if not looks_like_qt6_installed(inst68_root):
                    die("Qt 6.8 android build requires Qt 6.8 desktop host.")
                build_qt6_android(
                    src=wt68,
                    prefix=inst68_android_root,
                    build_dir=bld68_android_root,
                    host_prefix=inst68_root,
                    android_sdk=android_sdk,  # type: ignore[arg-type]
                    android_ndk=android_ndk,  # type: ignore[arg-type]
                    java_home=java17_home,  # type: ignore[arg-type]
                    clean_build_dir=args.clean_build_dirs,
                )

        log("Done.")

    finally:
        # macOS: restore original Xcode developer directory if we switched it
        if xcode_switched:
            xcode_restore(original_xcode_dir)


if __name__ == "__main__":
    main()

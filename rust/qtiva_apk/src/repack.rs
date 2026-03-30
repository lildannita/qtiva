use log::debug;
use qtiva_common::{Arch, QTIVA_AGENT_LIB_FOR_ANDROID};
use std::{
    fs::{self, File},
    io,
    path::{Path, PathBuf},
    process::Command,
};
use tempfile::TempDir;
use zip::{write::SimpleFileOptions, CompressionMethod, ZipArchive, ZipWriter};

use crate::{analyze::ApkInfo, error::ApkError, tools::AndroidTools};
use qtiva_pack::PackInfo;

/// Result of the repack pipeline: path to the signed APK.
#[derive(Debug)]
pub struct RepackedApk {
    signed_apk: PathBuf,
    /// Holds the temporary directory alive. Dropped when `RepackedApk` is dropped.
    _temp_dir: TempDir,
}

impl RepackedApk {
    /// Repack an APK with the agent and Qt dependencies.
    pub fn repack(
        apk_path: &Path,
        apk_info: &ApkInfo,
        abi: Arch,
        pack: &PackInfo,
        tools: &AndroidTools,
        main_lib_name: &str,
        qt_libs_dir: &Path,
        fallback_qt_libs_dir: Option<&Path>,
    ) -> Result<Self, ApkError> {
        let temp_dir = tempfile::tempdir().map_err(ApkError::TempDirFailed)?;
        let work_dir = temp_dir.path();

        debug!("Repacking APK: {}", apk_path.display());
        debug!("  Work dir: {}", work_dir.display());

        // Step 1: Unzip original APK into a temporary directory
        let unpack_dir = work_dir.join("unpacked");
        unzip_apk(apk_path, &unpack_dir)?;

        // Step 2: Copy agent `.so` from pack into `lib/{abi}/`
        let lib_dir = unpack_dir.join("lib").join(abi.as_ref());
        let agent_src = pack.agent_lib_path();
        let agent_dst = lib_dir.join(QTIVA_AGENT_LIB_FOR_ANDROID);
        debug!(
            "  Copying agent: {} -> {}",
            agent_src.display(),
            agent_dst.display()
        );
        fs::copy(&agent_src, &agent_dst).map_err(|e| ApkError::Io {
            path: agent_dst.clone(),
            source: e,
        })?;

        // Step 3: Copy only the missing Qt dependencies required by the agent.
        // The list of required deps comes from the pack manifest.
        // Priority: APK already has it > qt_libs_dir (user) > pack/lib (fallback).
        copy_required_agent_deps(
            &pack.manifest.pack.qt_deps,
            apk_info.qt_libs(),
            &lib_dir,
            qt_libs_dir,
            fallback_qt_libs_dir,
        )?;

        // Step 4: Patch the main app `.so` with `patchelf --add-needed`
        let main_lib_filename = format!("lib{main_lib_name}_{}.so", abi.as_ref());
        let main_lib_path = lib_dir.join(&main_lib_filename);
        if !main_lib_path.is_file() {
            return Err(ApkError::NoAppLib {
                abi: abi.as_ref().into(),
            });
        }
        run_patchelf(tools.patchelf(), &main_lib_path)?;

        // Step 5: Re-zip (excluding META-INF)
        let unsigned_apk = work_dir.join("unsigned.apk");
        zip_directory(&unpack_dir, &unsigned_apk)?;
        // Clean up: unpacked directory is no longer needed
        let _ = fs::remove_dir_all(&unpack_dir);

        // Step 6: Zipalign
        let aligned_apk = work_dir.join("aligned.apk");
        run_zipalign(tools.zipalign(), &unsigned_apk, &aligned_apk)?;
        // Clean up: unsigned APK is no longer needed
        let _ = fs::remove_file(&unsigned_apk);

        // Step 7: Sign with debug keystore (in-place)
        run_apksigner(tools.apksigner(), tools.debug_keystore(), &aligned_apk)?;

        // Rename to match the original APK filename
        let original_name = apk_path
            .file_name()
            .unwrap_or_else(|| std::ffi::OsStr::new("repacked.apk"));
        let signed_apk = work_dir.join(original_name);
        fs::rename(&aligned_apk, &signed_apk).map_err(|e| ApkError::Io {
            path: signed_apk.clone(),
            source: e,
        })?;

        debug!("APK repacked successfully: {}", signed_apk.display());

        Ok(Self {
            signed_apk,
            _temp_dir: temp_dir,
        })
    }

    #[inline]
    pub fn signed_apk(&self) -> &Path {
        &self.signed_apk
    }
}

// ==========================================================================
// Step 1: Unzip
// ==========================================================================

fn unzip_apk(apk_path: &Path, dest: &Path) -> Result<(), ApkError> {
    debug!("  Unzipping APK to {}", dest.display());

    let file = File::open(apk_path).map_err(|e| ApkError::Io {
        path: apk_path.into(),
        source: e,
    })?;
    let mut archive = ZipArchive::new(file).map_err(|e| ApkError::ZipError {
        path: apk_path.into(),
        source: e,
    })?;
    archive.extract(dest).map_err(|e| ApkError::ZipError {
        path: apk_path.into(),
        source: e,
    })?;

    Ok(())
}

// ==========================================================================
// Step 3: Copy only the required agent Qt dependencies
// ==========================================================================

/// Copy only the Qt `.so` libraries that the agent needs but the APK lacks.
fn copy_required_agent_deps(
    qt_deps: &[String],
    existing_qt_libs: &[String],
    lib_dir: &Path,
    qt_libs_dir: &Path,
    fallback_qt_libs_dir: Option<&Path>,
) -> Result<(), ApkError> {
    if qt_deps.is_empty() {
        debug!("  Pack manifest has no qt_deps, skipping deps copy");
        return Ok(());
    }

    let mut missing = Vec::new();

    // For each library in `qt_deps`:
    //   1. If it is already present in the APK (`existing_qt_libs`) - skip.
    //   2. Try to copy from `qt_libs_dir` (user-provided Qt installation).
    //   3. If not found there, try `fallback_qt_libs_dir` (pack's `lib/`).
    //   4. If still not found - collect into the missing list.
    for dep_name in qt_deps {
        // Already in the APK
        if existing_qt_libs.contains(dep_name) {
            debug!("  Agent dep already in APK, skipping: {}", dep_name);
            continue;
        }

        // Already in lib_dir (e.g. from a previous step)
        let dst = lib_dir.join(dep_name);
        if dst.exists() {
            debug!("  Agent dep already in lib dir, skipping: {}", dep_name);
            continue;
        }

        // Try primary source: user-provided qt_libs directory
        let primary = qt_libs_dir.join(dep_name);
        if primary.is_file() {
            debug!(
                "  Copying agent dep: {} -> {}",
                primary.display(),
                dst.display()
            );
            fs::copy(&primary, &dst).map_err(|e| ApkError::Io {
                path: dst.clone(),
                source: e,
            })?;
            continue;
        }

        // Try fallback source: pack's lib/ directory
        if let Some(fallback_dir) = fallback_qt_libs_dir {
            let fallback = fallback_dir.join(dep_name);
            if fallback.is_file() {
                debug!(
                    "  Copying agent dep (fallback): {} -> {}",
                    fallback.display(),
                    dst.display()
                );
                fs::copy(&fallback, &dst).map_err(|e| ApkError::Io {
                    path: dst.clone(),
                    source: e,
                })?;
                continue;
            }
        }

        missing.push(dep_name.clone());
    }

    if !missing.is_empty() {
        return Err(ApkError::MissingAgentDeps { libs: missing });
    }

    Ok(())
}

// ==========================================================================
// Step 4: patchelf
// ==========================================================================

fn run_patchelf(patchelf: &Path, target: &Path) -> Result<(), ApkError> {
    debug!(
        "  patchelf --add-needed {} {}",
        QTIVA_AGENT_LIB_FOR_ANDROID,
        target.display()
    );
    run_command(
        Command::new(patchelf)
            .arg("--add-needed")
            .arg(QTIVA_AGENT_LIB_FOR_ANDROID)
            .arg(target),
        "patchelf",
    )
}

// ==========================================================================
// Step 5: Zip
// (based on https://github.com/zip-rs/zip2/blob/master/examples/write_dir.rs)
// ==========================================================================

/// Re-zip a directory into an APK, excluding `META-INF/`.
fn zip_directory(source_dir: &Path, output: &Path) -> Result<(), ApkError> {
    debug!("  Zipping {} -> {}", source_dir.display(), output.display());

    let file = File::create(output).map_err(|e| ApkError::Io {
        path: output.into(),
        source: e,
    })?;
    let mut zip = ZipWriter::new(file);
    // Uses `CompressionMethod::Stored` (no compression) as required for APK format.
    let options = SimpleFileOptions::default().compression_method(CompressionMethod::Stored);

    zip_dir_recursive(source_dir, source_dir, &mut zip, options)?;

    zip.finish().map_err(|e| ApkError::ZipError {
        path: output.into(),
        source: e,
    })?;

    Ok(())
}

/// Recursively add files and directories to the ZIP writer.
fn zip_dir_recursive(
    base: &Path,
    current: &Path,
    zip: &mut ZipWriter<File>,
    options: SimpleFileOptions,
) -> Result<(), ApkError> {
    let entries = fs::read_dir(current).map_err(|e| ApkError::Io {
        path: current.into(),
        source: e,
    })?;

    for entry in entries {
        let entry = match entry {
            Ok(e) => e,
            Err(_) => continue,
        };
        let full_path = entry.path();
        let rel_path = full_path.strip_prefix(base).unwrap_or(&full_path);
        let rel_str = rel_path.to_string_lossy().replace('\\', "/");

        // Skip META-INF/ (old signature, will be replaced by apksigner)
        if rel_str.starts_with("META-INF") {
            continue;
        }

        if full_path.is_dir() {
            zip.add_directory(format!("{rel_str}/"), options)
                .map_err(|e| ApkError::ZipError {
                    path: full_path.clone(),
                    source: e,
                })?;
            zip_dir_recursive(base, &full_path, zip, options)?;
        } else {
            zip.start_file(&rel_str, options)
                .map_err(|e| ApkError::ZipError {
                    path: full_path.clone(),
                    source: e,
                })?;
            let mut f = File::open(&full_path).map_err(|e| ApkError::Io {
                path: full_path.clone(),
                source: e,
            })?;
            io::copy(&mut f, zip).map_err(|e| ApkError::Io {
                path: full_path.clone(),
                source: e,
            })?;
        }
    }

    Ok(())
}

// ==========================================================================
// Step 6: Zipalign
// ==========================================================================

fn run_zipalign(zipalign: &Path, input: &Path, output: &Path) -> Result<(), ApkError> {
    debug!(
        "  zipalign -f -p 4 {} {}",
        input.display(),
        output.display()
    );
    run_command(
        Command::new(zipalign)
            .arg("-f")
            .arg("-p")
            .arg("4")
            .arg(input)
            .arg(output),
        "zipalign",
    )
}

// ==========================================================================
// Step 7: Sign (in-place)
// ==========================================================================

fn run_apksigner(apksigner: &Path, keystore: &Path, apk: &Path) -> Result<(), ApkError> {
    debug!("  apksigner sign (in-place) {}", apk.display());
    run_command(
        Command::new(apksigner)
            .arg("sign")
            .arg("--ks")
            .arg(keystore)
            .arg("--ks-pass")
            .arg("pass:android")
            .arg("--key-pass")
            .arg("pass:android")
            .arg(apk),
        "apksigner",
    )
}

// ==========================================================================
// Helpers
// ==========================================================================

/// Run an external command, returning Ok(()) on success or an error with stderr.
fn run_command(cmd: &mut Command, name: &str) -> Result<(), ApkError> {
    let output = cmd.output().map_err(|e| ApkError::Io {
        path: name.into(),
        source: e,
    })?;

    if !output.status.success() {
        let stderr = String::from_utf8_lossy(&output.stderr).to_string();
        let code = output.status.code().unwrap_or(-1);
        return Err(ApkError::CommandFailed {
            command: name.into(),
            code,
            stderr,
        });
    }

    Ok(())
}

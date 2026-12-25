# Run environment

## Environment variables at launch

| Variable | What it does |
|---|---|
| `QTIVA_PACKS_DIR` | Sets the folder that contains the [agent packs](#agent-packs). Other places are not searched |
| `QTIVA_DEBUG=1` | Turns on a detailed log of qtiva itself and of the agent. The agent log goes to the output of the app under test. In playback you can see it if [`show_app_log`](config.md#playback-playback) is on in the config. On Android the agent log is not turned on |
| `QT_LOGGING_RULES` | Turns on logging by category, for example `qtiva.app.*=true` |
| `RUST_LOG` | Turns on the log of the Rust part, for example `debug` |
| `ANDROID_HOME`, `ANDROID_SDK`, `ANDROID_SDK_ROOT` | Set the folder of the Android SDK. One variable is enough |

Names with the `QTIVA_` prefix are reserved. You cannot set such variables in the [config](config.md#variables-var) or with [`setEnv()`](script-api.md#setenvname-value).

## Agent packs

An agent pack is made for one version of Qt, one platform and one architecture. Its name looks like `qtiva-pack-<platform>-<architecture>-qt<major><minor>/`. A pack contains the agent library, a `manifest.toml` description and a `lib/` folder with Qt libraries. qtiva selects a pack by the Qt version of the app under test.

qtiva checks these places in order and takes packs only from the first one it finds.

1. `QTIVA_PACKS_DIR`, if it is set. If there is no such folder, this is an error.
2. The `packs` folder next to the folder that contains the qtiva executable. For example, for `builds/release/bin/qtiva` this is `builds/release/packs`.
3. All the system folders from the table together.

| System | Folders |
|---|---|
| Linux | `/usr/local/share/qtiva/packs`, `/usr/share/qtiva/packs` |
| macOS | `~/Library/Application Support/qtiva/packs`, `/Library/Application Support/qtiva/packs` |
| Windows | `%LOCALAPPDATA%\qtiva\packs`, `%ProgramData%\qtiva\packs` |

After a normal [build](../building.md#what-appears-in-the-build-folder) the packs are already in the `packs` folder next to `bin`, and there is nothing to set up.

## Android

You need the following components and settings.

- The Android SDK with `platform-tools` (`adb`) and `build-tools` (`aapt2`, `zipalign`, `apksigner`). qtiva looks for it in the `ANDROID_HOME`, `ANDROID_SDK` and `ANDROID_SDK_ROOT` variables, then in the standard folder (`~/Android/Sdk`, `~/Library/Android/sdk`, `%LOCALAPPDATA%\Android\Sdk`). The newest version of `build-tools` is used.
- `patchelf` in `PATH`.
- Java for `apksigner`.
- The `~/.android/debug.keystore` key with the password `android`. It is needed because qtiva adds the agent to the APK and signs the file again. Android Studio and Gradle builds create this key. You cannot give another path.
- [Agent packs](../building.md#cmake-settings) for Android.

If [`device`](config.md#android-profile) is not set in the config, exactly one device must be connected.

> [!WARNING]
> The data of the app on the device will be lost. qtiva removes the app together with its data before installing it and after closing it.

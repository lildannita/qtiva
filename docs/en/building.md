# Building qtiva

## Requirements

- CMake 3.21 or newer
- Ninja
- A compiler with C++17 support
- Python 3
- Rust, the version is set in `rust-toolchain.toml`
- Qt 5.15, or Qt 6.5 or newer
- For Linux agents: `readelf` from the `binutils` package
- For Android agents: the Android SDK, the Android NDK and JDK 17

| What is built | Qt modules |
|---|---|
| The qtiva program | Core, Widgets, Network, Qml, Svg |
| Desktop agent | Core, Widgets, Quick, Network, Test |
| Android agent | The same modules, plus AndroidExtras for Qt 5.15 |
| Test apps | Core, Gui, Widgets, Quick, QuickControls2, Test |

Use Qt from the official installer or build it yourself. Qt from Debian, Ubuntu and Fedora packages is not supported.

## Building

```bash
cmake --preset release -DQTIVA_AGENT_QT_DIRS="/path/to/Qt"
cmake --build --preset release
```

To build Android agents, turn on `QTIVA_BUILD_ANDROID_AGENTS` and add your installations of Qt for Android to `QTIVA_AGENT_QT_DIRS`. To run tests on Android, set up the [environment](reference/environment.md#android).

You can also build qtiva without a preset, for example with another generator or in another folder. In that case, set the build type yourself.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DQTIVA_AGENT_QT_DIRS="/path/to/Qt"
```

### What appears in the build folder

These are the main files. The Qt versions and platforms depend on your settings.

```text
builds/release/
├── bin/
│   └── qtiva                            the qtiva program
├── packs/                               agent packs
│   ├── qtiva-pack-linux-x86_64-qt68/
│   │   ├── agent/                       agent library
│   │   ├── lib/                         Qt libraries for the agent
│   │   └── manifest.toml                description of the pack
│   └── qtiva-pack-android-arm64-v8a-qt68/
├── test_apps/                           test apps
│   └── qt-6.8.3/
│       ├── linux-x86_64/bin/            executables
│       └── android-arm64-v8a/apk/       APK files
└── ...                                  intermediate build files
```

The `test_apps` folder appears only with `QTIVA_BUILD_TEST_APPS=ON`, and the Android files only with `QTIVA_BUILD_ANDROID_AGENTS=ON`.

### CMake settings

| Setting | Default | What it sets |
|---|---|---|
| `QTIVA_AGENT_QT_DIRS` | The Qt that the qtiva program is built with | [Paths to Qt](#paths-to-qt) for agents and test apps |
| `QTIVA_DAEMON_QT_DIR` | [Selected automatically](#qt-for-the-qtiva-program) | Path to Qt for the qtiva program |
| `QTIVA_BUILD_DESKTOP_AGENTS` | `ON` | Build agents and test apps for desktop |
| `QTIVA_BUILD_ANDROID_AGENTS` | `OFF` | Build agents and test apps for Android |
| `QTIVA_BUILD_TEST_APPS` | `OFF` | Build test apps |
| `QTIVA_ANDROID_ABIS` | `arm64-v8a;x86_64` | Android architectures |
| `QTIVA_ANDROID_API_LEVEL` | `24` | Android API level |
| `QTIVA_ANDROID_SDK` | `ANDROID_HOME`, `ANDROID_SDK` or `ANDROID_SDK_ROOT` from the environment | Path to the Android SDK |
| `QTIVA_ANDROID_NDK` | `ANDROID_NDK` from the environment | Path to the Android NDK |
| `QTIVA_JAVA_HOME` | `JAVA_HOME` from the environment, otherwise the usual places are searched for JDK 17 | Path to JDK 17 |

`QTIVA_AGENT_QT_DIRS` and `QTIVA_ANDROID_ABIS` accept several values separated by `;`.

You can also set `QTIVA_AGENT_QT_DIRS` and `QTIVA_DAEMON_QT_DIR` as environment variables. In an environment variable, paths are separated as in `PATH`: by `:` on Linux and macOS, by `;` on Windows.

### Paths to Qt

`QTIVA_AGENT_QT_DIRS` accepts three kinds of paths, and you can combine them.

| Which path to give | Example | What is found |
|---|---|---|
| The folder of one Qt installation (it contains `bin` and `lib`) | `$HOME/Qt/6.8.3/gcc_64` | This installation |
| A folder with several installations | `$HOME/Qt` | All installations up to three levels deep |
| The CMake folder of one of the versions, if Qt 5 and Qt 6 are installed together | `/usr/lib/cmake/Qt6` | Only Qt 6 |

One agent is built for each `major.minor` version found and each architecture. If several installations fit, for example Qt 6.8.3 and 6.8.5, the one whose path you gave directly is used. If there is no such path, the newest one is used.

If `QTIVA_AGENT_QT_DIRS` is not set, one agent is built, for the same Qt that the qtiva program is built with. In that case, set this Qt [in another way](#qt-for-the-qtiva-program), for example in `QTIVA_DAEMON_QT_DIR`.

### Qt for the qtiva program

The qtiva program itself is built with one version of Qt. You can give it in `QTIVA_DAEMON_QT_DIR`. If qtiva is embedded in another CMake project that has already found Qt, the Qt of that project is used.

If neither applies, Qt is selected in this order.

1. The kit selected in Qt Creator (`QT_QMAKE_EXECUTABLE`)
2. The first Qt from `CMAKE_PREFIX_PATH`
3. The newest suitable version from `QTIVA_AGENT_QT_DIRS`

### Targets

| Target | What it builds |
|---|---|
| `qtiva_daemon` | The qtiva program |
| `qtiva_agents` | Agents and their packs |
| `qtiva_test_apps` | Test apps. The target is available only with `QTIVA_BUILD_TEST_APPS=ON` |
| `qtiva` | Everything that is turned on in the settings |

### Presets

`cmake --preset <name>` configures a build in `builds/<name>`. All presets need Ninja.

| Name | Build type | Qt for qtiva | Android agents | Test apps |
|---|---|---|---|---|
| `release` | RelWithDebInfo | Selected automatically | No | No |
| `dev-qt68`, `dev-qt65`, `dev-qt515` | Debug | 6.8, 6.5, 5.15 | No | Yes |
| `dev-qt68-android`, `dev-qt65-android`, `dev-qt515-android` | Debug | 6.8, 6.5, 5.15 | Yes | Yes |
| `test-qt68`, `test-qt65`, `test-qt515` | RelWithDebInfo | 6.8, 6.5, 5.15 | No | Yes |
| `test-qt68-android`, `test-qt65-android`, `test-qt515-android` | RelWithDebInfo | 6.8, 6.5, 5.15 | Yes | Yes |

To use qtiva, choose `release`. The other presets are for developing qtiva itself. You can change the settings of a preset with `-D`, for example add `-DQTIVA_BUILD_ANDROID_AGENTS=ON`.

The version in the name of a preset refers only to the Qt that the qtiva program is built with. The Qt versions for agents are set by `QTIVA_AGENT_QT_DIRS`.

The development presets take the path to this Qt from the `QTIVA_QT68_DIR`, `QTIVA_QT65_DIR` or `QTIVA_QT515_DIR` environment variable. For example, set `QTIVA_QT515_DIR` for `dev-qt515`. Without it, CMake reports `Cannot use disabled configure preset`.

## Tools for developing qtiva

### `tests/dev/qtiva.yml`

A sample config for quick recording and playback with the test apps. The beginning of the file explains how to copy it to `tests/dev/local/` and run it. Git ignores the `local` folder.

### `tools/run-e2e.py`

Runs the scripts from `tests/e2e/manifest.toml` on the test apps. It needs Python 3.11 or newer and a build with `QTIVA_BUILD_TEST_APPS=ON`.

| Argument | What it does |
|---|---|
| `--build-dir <folder>` | Which build to test. By default, it is taken from the `QTIVA_BUILD_DIR` environment variable |
| `--platform <name>` | Platform of the apps: the computer's system (default) or `android` |
| `--qt <major.minor>` | Test only this version of Qt. For several versions: `--qt 6.5 --qt 6.8` |
| `--filter <pattern>` | Run only matching scripts. For several patterns: `--filter 'widgets/*' --filter 'quick/*'` |
| `--device <serial>` | Serial number of the Android device from `adb devices`. By default, the only connected device |
| `--timeout <seconds>` | Maximum time for one script, 300 seconds by default |
| `--slow` | Perform one action per second, so that you can follow the test on the screen |

A detailed log is written to `<build>/e2e.log`.

### `tools/build-qt.py <Qt repository folder>`

Builds Qt 5.15, 6.5 and 6.8. If the repository does not exist, the script downloads it. On Linux and macOS, it also builds Qt for Android. To skip this part, add `--skip-android`.

On Linux and macOS you need Git, Perl, CMake and Ninja. Android needs the SDK, the NDK, JDK 11 (Qt 5.15) and JDK 17 (Qt 6). Qt 6.8 on macOS needs the full Xcode, not only the Command Line Tools.

For each version, the script creates a separate working copy (`git worktree`) next to the repository.

> [!WARNING]
> Uncommitted changes in the submodules of the working copy will be lost. The script resets them with `git reset --hard` and `git clean`.

| Argument | Where it works | What it does |
|---|---|---|
| `--skip-qt515`, `--skip-qt65`, `--skip-qt68` | Everywhere | Skip a version |
| `--clean-build-dirs` | Everywhere | Delete the build folders after installation |
| `--dry-run` | Everywhere | Only show the commands |
| `--skip-desktop`, `--skip-android` | Linux, macOS | Skip Qt for desktop or for Android |
| `--android-sdk`, `--android-ndk` | Linux, macOS | Paths to the SDK and the NDK |
| `--java-home-11`, `--java-home-17` | Linux, macOS | Paths to the JDK for Qt 5.15 and for Qt 6 |
| `--toolchain mingw\|msvc` | Windows | **Required.** Compiler |
| `--msys2-path` | Windows | MSYS2 folder, `C:\msys64` by default |

### `tools/build-agents.py` and `tools/build-test-apps.py`

CMake runs these scripts. You usually do not need to run them by hand.

| Argument | What it does |
|---|---|
| `--source-dir <folder>` | **Required.** Folder with the sources |
| `--output-dir <folder>` | **Required.** Build folder |
| `--qt-dir <path>` | [Path to Qt](#paths-to-qt). For several paths: `--qt-dir <path 1> --qt-dir <path 2>` |
| `--qt-installs-file <file>` | A ready list of Qt installations instead of `--qt-dir` |
| `--android-abis <list>` | Android architectures separated by commas |
| `--android-sdk`, `--android-ndk`, `--java-home`, `--android-api-level` | Android settings |
| `--skip-desktop`, `--skip-android` | Skip the build for desktop or for Android |
| `--force` | Rebuild even if already built |
| `--quiet` | Print fewer messages |

`build-agents.py` has three more arguments.

| Argument | What it does |
|---|---|
| `--packs-dir <folder>` | **Required.** Folder for the finished packs |
| `--build-type <type>` | Build type, `RelWithDebInfo` by default |
| `--core-version <version>` | Version of qtiva in `manifest.toml`, `0.0.0` by default |

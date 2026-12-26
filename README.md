<p align="center">
  <img src="docs/images/qtiva-banner.svg" width="1200" height="288" alt="qtiva">
</p>

<h1 align="center">qtiva · GUI Test Automation for Qt</h1>

<p align="center">
  <a href="https://github.com/lildannita/qtiva/releases"><img src="docs/images/badge-release.svg" width="112" height="26" alt="Release · 0.1.1"></a>
  <a href="#building"><img src="docs/images/en/badge-implementation.svg" width="164" height="26" alt="Built with · C++ · Rust"></a>
  <a href="LICENSE"><img src="docs/images/en/badge-license.svg" width="130" height="26" alt="License · GPL-3.0"></a>
</p>

<p align="center">
  <a href="#support"><img src="docs/images/badge-qt.svg" width="130" height="26" alt="Qt · 5.15 / 6.5 / 6.8"></a>
  <a href="#support"><img src="docs/images/en/badge-toolkits.svg" width="240" height="26" alt="GUI under test · QtWidgets / QtQuick"></a>
  <a href="docs/en/reference/script-api.md"><img src="docs/images/en/badge-scripting.svg" width="153" height="26" alt="Scripting · JavaScript"></a>
</p>

<p align="center">
  <a href="#support"><img src="docs/images/en/badge-linux.svg" width="257" height="26" alt="Linux · Supported"></a><br>
  <a href="#support"><img src="docs/images/en/badge-macos.svg" width="257" height="26" alt="macOS · Supported"></a><br>
  <a href="#support"><img src="docs/images/en/badge-android.svg" width="257" height="26" alt="Android · Supported"></a><br>
  <a href="#support"><img src="docs/images/en/badge-windows.svg" width="257" height="26" alt="Windows · Needs testing"></a>
</p>

<p align="center">
  <b>English</b> | <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  <b><a href="docs/en/getting-started.md">First test</a></b> · <a href="#building">Building</a> · <a href="#usage">Usage</a> · <a href="docs/en/reference/README.md">Reference</a>
</p>

qtiva records what you do in a Qt app and saves it as a JavaScript script. To add a check, select a UI element and mark the properties you need while you record.

When qtiva plays a script back, it simulates mouse clicks, key presses and touches. This lets you check how the app responds to what a user does.

## Test example

Let's check how a converter turns degrees Celsius into degrees Fahrenheit. We record the actions for one value and then add a loop to check three values.

```js
const converter = launch("converter");
use(converter);

function checkTemperature(celsius, fahrenheit) {
    setText("celsiusInput", String(celsius));
    buttonClick("convertButton");
    verify("fahrenheitLabel", "text", fahrenheit + " °F");
}

const temperatures = [[-40, -40], [0, 32], [100, 212]];
for (const [celsius, fahrenheit] of temperatures) {
    checkTemperature(celsius, fahrenheit);
}

close(converter);
```

The `checkTemperature` function runs three commands for each pair of values.

1. `setText` waits until the input field is available and moves the focus to it. Then it deletes the old text and types the new value, as if from the keyboard.
2. `buttonClick` clicks the button that converts the temperature.
3. `verify` waits until the result field shows the expected temperature, for example `32 °F`. If the time runs out, the report shows the script line and the expected and actual values.

A built-in JavaScript engine (ES2016) runs the scripts. You can write your own functions, use loops and handle exceptions. All qtiva commands are available without an import.

[Record your first test with an app from the repository](docs/en/getting-started.md)

## Features

| Feature | How it works |
| --- | --- |
| Working with the UI | A script can type text, select table rows, open menus and check the properties of Qt objects |
| Finding objects by name | Paths to objects are stored in a [separate file](docs/en/reference/mapping.md). If an element has moved, you only need to change its path in one place |
| Several apps in one test | One script can control apps on different devices, for example on a computer and an Android phone |
| Running from the command line | qtiva prints a report to the terminal. In CI, the exit code tells you the result of the tests |

## Support

qtiva tests QtWidgets and QtQuick apps. You do not need to change the source code of the app.

Linux, macOS and Android are supported. Windows needs more testing.

When qtiva launches an app, it loads an agent into it. The agent is a library that finds objects, records actions and runs script commands.

> [!IMPORTANT]
> The app must use shared Qt libraries. The agent and the app must have the same major and minor version of Qt. For example, Qt 6.8.5 needs an agent for Qt 6.8.

The build of qtiva and its agents has been tested with Qt 5.15, 6.5 and 6.8. A single `qtiva` program can work with agents for all three versions.

[Platform and UI toolkit limitations](docs/en/limitations.md)

## Building

You need CMake 3.21 or newer, Ninja, a compiler with C++17 support, Python 3, [Rust](https://rustup.rs) and Qt.

### Linux and macOS

This example builds qtiva with agents for Qt 5.15, 6.5 and 6.8. In `QTIVA_AGENT_QT_DIRS`, list the folders of your Qt installations separated by `;`. Each of them contains `bin` and `lib`. For one version, one path is enough. You can also give a [folder that contains several installations](docs/en/building.md#paths-to-qt).

```bash
git clone --recurse-submodules https://github.com/lildannita/qtiva.git
cd qtiva

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="$HOME/Qt/Qt-5.15;$HOME/Qt/Qt-6.5;$HOME/Qt/Qt-6.8"
cmake --build --preset release
```

The qtiva program will be at `builds/release/bin/qtiva` and the agents in `builds/release/packs/`. qtiva picks the right agent when it launches an app.

### Agents for Android

Android agents need the Android SDK, the Android NDK, JDK 17 and Qt for Android. Add the path to this Qt to `QTIVA_AGENT_QT_DIRS` and turn on `QTIVA_BUILD_ANDROID_AGENTS`.

This example adds an agent for Qt 6.8 on Android x86_64 to the three desktop agents.

```bash
desktop="$HOME/Qt/Qt-5.15;$HOME/Qt/Qt-6.5;$HOME/Qt/Qt-6.8"
android="$HOME/Qt/Qt-6.8-Android-x86_64"

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="$desktop;$android" \
  -DQTIVA_BUILD_ANDROID_AGENTS=ON \
  -DQTIVA_ANDROID_ABIS=x86_64
cmake --build --preset release
```

[Qt modules, CMake settings and presets](docs/en/building.md) · [Setting up the environment for Android](docs/en/reference/environment.md#android)

## Usage

To run qtiva from any folder, add `builds/release/bin` to the `PATH` of the current terminal. Run the first command in the root of the qtiva repository, then go to the folder of your project.

```bash
export PATH="$PWD/builds/release/bin:$PATH"
cd /path/to/converter
```

### 1. Describe the app

Create a `qtiva.yml` file in the project folder. The file can have any name: you pass its path in the command. In this example, the converter has two launch profiles. qtiva picks the profile for your system. In `path`, give the path to the executable relative to the folder that contains `qtiva.yml`.

```yaml
project: Temperature Converter

apps:
  converter:
    mapping: mappings/converter.yml
    profiles:
      linux:
        path: ./bin/converter
      macos:
        path: ./Converter.app/Contents/MacOS/Converter

record:
  output_dir: scripts
  platform_in_launch: false

playback:
  scripts: [scripts/temperature.js]
  show_elapsed: true
```

### 2. Record the actions and a check

```bash
qtiva qtiva.yml --record
```

1. Open the [applications panel](docs/en/reference/record.md#applications-panel), select `converter` and click **Launch**.
2. Type `0` and click the button that converts the temperature.
3. Open the [verification panel](docs/en/reference/record.md#verification-panel). In the converter window, click the result `32 °F`.
4. Mark the `text` property and click **Accept Selection**.
5. Click **Complete** and confirm that you want to save.

qtiva saves the script to the `scripts` folder. By default, the file name contains the date and a sequence number. Rename the file to `temperature.js`, the name given in the `playback` section of the config.

qtiva writes the names of the objects and the paths to them to `mappings/converter.yml`. In the [example](#test-example) we named the objects `celsiusInput`, `convertButton` and `fahrenheitLabel`. If you want to use the same names, change them in this file and in the script.

### 3. Run the test

```bash
qtiva qtiva.yml --playback
```

The terminal shows which tests passed and where errors occurred. If you turn on [`show_elapsed`](docs/en/reference/config.md#playback-playback), as in the example above, qtiva also shows how long each command took.

> [!TIP]
> To get hints for commands and object names in VS Code, run `qtiva qtiva.yml --setup-editor` and open the folder with the config.

## Documentation

- [First test with an app from the repository](docs/en/getting-started.md)
- [Record panel](docs/en/reference/record.md)
- [JavaScript commands](docs/en/reference/script-api.md)
- [App, recording and playback settings](docs/en/reference/config.md)
- [Command line and exit codes](docs/en/reference/cli.md)

## License

[GPL-3.0](LICENSE)

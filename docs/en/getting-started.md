# Your first test with qtiva

In this guide you build qtiva together with the `widgets_app` test app and record your first test. The test clicks a button and checks the text. Then you run the test and look at the report.

The commands in this guide are for Linux and macOS.

## 1. Build qtiva and the test apps

You need CMake 3.21 or newer, Ninja, a compiler with C++17 support, Python 3, Rust and Qt. For the first test, use one of the tested versions of Qt: 5.15, 6.5 or 6.8.

Replace `/path/to/Qt` with the path to your Qt installation. This is the folder that contains `bin` and `lib`.

```bash
git clone --recurse-submodules https://github.com/lildannita/qtiva.git
cd qtiva

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="/path/to/Qt" \
  -DQTIVA_BUILD_TEST_APPS=ON
cmake --build --preset release
```

| What is built | Where to find it |
|---|---|
| The qtiva program | `builds/release/bin/qtiva` |
| Agents that qtiva loads into apps | `builds/release/packs/` |
| Test apps, including `widgets_app` | `builds/release/test_apps/` |

Find the `widgets_app` you have built and note its path. If there are several files, choose the one for your Qt version and platform.

```bash
find builds/release/test_apps -type f -name widgets_app
```

[Build requirements and settings](building.md)

## 2. Describe the app

In the root of the repository, add the qtiva program to `PATH` and create a temporary folder for the config and the recording.

```bash
export PATH="$PWD/builds/release/bin:$PATH"
mkdir -p tmp/first-test
cd tmp/first-test
```

Run the other commands in the same terminal. `PATH` is changed only there.

Create `qtiva.yml` here. In the profile for your system, after `${ROOT}/`, give the path you found in the first step. The `ROOT` variable is the path from the folder with the config to the root of the repository.

```yaml
project: demo

env:
  ROOT: ../..

apps:
  widgets_app:
    mapping: mappings/widgets_app.yml
    profiles:
      linux:
        path: ${ROOT}/builds/release/test_apps/qt-<version>/<linux-platform>/bin/widgets_app
      macos:
        path: ${ROOT}/builds/release/test_apps/qt-<version>/<macos-platform>/bin/widgets_app

record:
  output_dir: scripts
  platform_in_launch: false

playback:
  scripts: [scripts/first_test.js]
  show_elapsed: true
```

## 3. Record the test

```bash
qtiva qtiva.yml --record
```

The record panel opens.

1. Open the [applications panel](reference/record.md#applications-panel), select `widgets_app` and click **Launch**. The app window opens.
2. In the app, on the **Buttons** tab, click the **Push** button. At the bottom of the window, the **Last event** line shows `buttonsPush: clicked (1)`.
3. Open the [verification panel](reference/record.md#verification-panel) and click the text `buttonsPush: clicked (1)` in the app. The panel shows the properties of this label.
4. Mark the `text` property and click **Accept Selection**.
5. Click **Complete** and confirm that you want to save. The app closes.

Find the new script in the `scripts` folder and rename it to `first_test.js`. This is the name given in `playback.scripts`.

The script looks roughly like this.

```js
let widgets_app = launch("widgets_app");

use(widgets_app);
buttonClick("Push");
verify("obj_lastEvent", "text", "buttonsPush: clicked (1)");

close(widgets_app);
```

The script clicks **Push** and checks the value of the `text` property of the **Last event** line. `Push` and `obj_lastEvent` are the names by which the script finds the button and the line. qtiva saves these names and the paths to the objects in `mappings/widgets_app.yml`. If an object moves, you can update its path in this [mapping file](reference/mapping.md).

## 4. Run the test

```bash
qtiva qtiva.yml --playback
```

qtiva launches the app, clicks **Push**, checks the text and closes the window. The report appears in the terminal, and its last line shows the overall result.

```text
[qtiva]  ✓ launch (widgets_app) · 0.413 s
[qtiva]  ✓ use (widgets_app) · 0.000 s
[qtiva]  ✓ buttonClick @ Push (widgets_app) · 0.027 s
...
  Session result: PASSED (1 of 1 scripts passed)
```

> [!TIP]
> To follow the actions on the screen, add `step_delay: 1s` to the [`playback`](reference/config.md#playback-playback) section. qtiva will pause between actions.

## 5. Find the cause of an error in the report

To see a report about a failed check, change the text `clicked (1)` to `clicked (2)` in the `verify` call and run the test again.

```text
verify @ obj_lastEvent (widgets_app), line 5:
   Verification failed for 'obj_lastEvent': property 'text' is "buttonsPush: clicked (1)" (QString), expected "buttonsPush: clicked (2)" (string)
```

The report shows the command, the script line and both values. The app showed `clicked (1)`, but the script expected `clicked (2)`. Change the text back to `clicked (1)` and run the test once more.

## 6. Turn on hints in the editor

```bash
qtiva qtiva.yml --setup-editor
```

Open the `tmp/first-test` folder in VS Code. When you edit the script, the editor suggests qtiva commands with their descriptions and the names of objects.

[Setting up hints in the editor](reference/cli.md#--setup-editor)

## Use qtiva with your own app

1. Build an agent for the same major and minor version of Qt as the app has. To do this, add the [path to this Qt](building.md#paths-to-qt) to `QTIVA_AGENT_QT_DIRS`. Separate several paths with `;`.
2. Add the app to `apps`. In `path`, give the path to the executable relative to the folder with `qtiva.yml`. If the app is built as an `.app` bundle on macOS, give the file inside it, for example `Editor.app/Contents/MacOS/Editor`.
3. If you can change the app, give the objects clear names with `objectName`. Then the [paths](reference/mapping.md#how-a-path-is-built) in the mapping file are easier to read and do not change when new objects appear nearby.

Before you run it, check the [limitations](limitations.md), including the requirements for Qt libraries.

- [Recording scripts](reference/record.md)
- [JavaScript commands](reference/script-api.md)
- [Configuration of apps and profiles](reference/config.md)
- [The whole reference](reference/README.md)

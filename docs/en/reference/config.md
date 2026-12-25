# The `qtiva.yml` config

The documentation calls the config `qtiva.yml`, but it can have any name, for example `smoke.yml`. qtiva takes the path to it from the command line: `qtiva smoke.yml --playback`.

An unknown field in any section is an error.

## Root

| Field | Type | Default | What it is |
|---|---|---|---|
| `project` | String | **Required** | Project name in the title of the [record panel](record.md#panel) and in the `{project}` substitution in the [script name](#script-file-name) |
| `apps` | Map | **Required** | [Apps](#app-appsid), at least one. The key is the id for [`launch()`](script-api.md#launchappid-profile-timeout---app) |
| `env` | Map | Empty | Variables for all apps and for [`${VAR}` substitution](#variables-var) |
| `record` | Section | None | [Recording settings](#recording-record), needed for `--record` |
| `playback` | Section | None | [Playback settings](#playback-playback), needed for `--playback` |
| `unsafe_pack_libs_fallback` | bool | `false` | Also take missing Qt libraries from the `lib/` folder of the [agent pack](environment.md#agent-packs) |

## App: `apps.<id>`

| Field | Type | Default | What it is |
|---|---|---|---|
| `mapping` | Path | **Required** | [Mapping file](mapping.md) |
| `profiles` | Map | **Required** | [Launch profiles](#profile-names), at least one |
| `args` | List of strings | Empty | [Command line arguments](#command-line-arguments) for all profiles of this app |
| `env` | Map | Empty | [Variables](#variables-var) for all profiles of this app |
| `copy_of` | App id | None | Use another app [as a base](#copy_of) |

The `mapping` and `profiles` fields can be inherited through [`copy_of`](#copy_of).

### Profile names

The name of a profile starts with `linux`, `macos`, `windows` or `android`. After the platform name you can add a suffix with a hyphen, for example `linux-debug` or `android-tablet`. An empty suffix (`linux-`) or another platform is an error.

The profile is selected in the call to [`launch()`](script-api.md#launchappid-profile-timeout---app).

| Call | Profile |
|---|---|
| `launch("app")` | `<platform>` |
| `launch("app", "debug")` | `<platform>-debug` |
| `launch("app", "linux-debug")` | `linux-debug`, as written |

`<platform>` is replaced with the value of [`target_platform`](#playback-playback) from the playback profile. If it is not set, the system that qtiva runs on is used.

### Desktop profile: `linux`, `macos`, `windows`

| Field | Type | Default | What it is |
|---|---|---|---|
| `path` | Path | **Required** | Executable of the app. For an `.app` bundle on macOS, give the file inside it, for example `Editor.app/Contents/MacOS/Editor` |
| `args` | List of strings | `args` from `apps.<id>` | [Command line arguments](#command-line-arguments) for this profile. They replace `args` from `apps.<id>` |
| `env` | Map | Empty | [Variables](#variables-var) of the profile |
| `working_dir` | Path | The folder qtiva is run from | Working folder of the app |
| `qt_libs` | Path | Detected from the app executable | Folder with the Qt libraries of the app |

The `apk`, `architecture`, `device` and `intent_extras` fields are not allowed here.

### Command line arguments

The arguments that qtiva launches your app with are set in the `args` field. You can use it in two places.

- `args` in `apps.<id>` applies to all profiles of the app.
- `args` in a profile applies only to that profile and replaces the whole shared list. The two lists are not combined.

```yaml
apps:
  editor:
    mapping: mappings/editor.yml
    args: ["--lang", "ru"]
    profiles:
      linux:
        path: ./bin/editor
      linux-debug:
        path: ./bin/editor-debug
        args: ["--verbose"]
```

| Profile | How the app is launched |
|---|---|
| `linux` | `editor --lang ru` |
| `linux-debug` | `editor-debug --verbose` |

To keep `--lang ru` in `linux-debug` too, repeat it in the profile: `args: ["--lang", "ru", "--verbose"]`.

### Android profile

| Field | Type | Default | What it is |
|---|---|---|---|
| `apk` | Path | **Required** | APK file |
| `qt_libs` | Path | **Required** | Folder with the Qt libraries for Android, usually `<Qt for Android installation>/lib`. Libraries that the agent lacks are added to the APK |
| `architecture` | String | Detected from the APK | **Required if the APK has several architectures.** `arm64-v8a` or `x86_64`, used to install and launch the app |
| `device` | String | The only connected device | Serial number of the device from `adb devices` |
| `env` | Map | Empty | Variables for [`${VAR}` substitution](#variables-var) in this profile. They are not passed to the app |
| `intent_extras` | Map | Empty | [Launch parameters of the Activity](#intent_extras-parameters) |

The `path` and `working_dir` fields are not allowed here. `args` has no effect on Android.

### `intent_extras` parameters

A key in `intent_extras` consists of a type and a name. The beginning of the key sets the type.

| Beginning of the key | Value |
|---|---|
| `es_` | String |
| `ez_` | `true` or `false` |
| `ei_` | Integer, 32 bits |
| `el_` | Integer, 64 bits |
| `ef_` | Number |
| `eu_` | String with a URI |
| `esa_` | List of strings |
| `eia_` | List of integers, 32 bits |
| `ela_` | List of integers, 64 bits |

```yaml
intent_extras:
  es_user: ${TEST_USER}
  ez_demo: true
  eia_ids: [1, 2, 3]
```

The name after the type must not be empty or start with `QTIVA_`. [`${VAR}` substitution](#variables-var) works in strings, URIs and lists of strings.

### Relative paths

All relative paths in `qtiva.yml` are resolved from the folder that contains it. This applies to the `mapping`, `path`, `working_dir`, `qt_libs`, `apk`, `scripts`, `output_dir` and `screenshot_dir` fields. The folder qtiva is run from does not affect them.

If the build is far from the config, put the path to the project root into a [variable](#variables-var).

```yaml
env:
  ROOT: ../..
apps:
  editor:
    mapping: editor.yml
    profiles:
      linux:
        path: ${ROOT}/build/bin/editor
```

- The path in [`--script`](cli.md#--script) is relative to the current folder.
- The values of `args` and `env` are passed to the app unchanged. The app handles relative paths in them itself, usually from its working folder.
- If `working_dir` is not set, the app is launched in the folder qtiva is run from.

## Recording: `record`

| Field | Type | Default | What it is |
|---|---|---|---|
| `output_dir` | Path | **Required** | Folder for scripts. If it does not exist, it is created |
| `script_template` | String | `test_{date}_{index:03}.js` | [Template of the file name](#script-file-name) without `/` and `\`. The folder is set by `output_dir` |
| `indent_width` | Integer >= 0 | `4` | Indent inside loops |
| `text_index_behavior` | String | `OnlyIndex` | [How to record the selection of an item](#selecting-an-item-by-index-or-text) |
| `generate_cycles` | bool | `false` | [Fold identical actions](record.md#what-you-get) in a row into a `for` loop |
| `cycle_min_count` | Integer >= 0 | `3` | Minimum number of repeats for a loop. With 0 or 1, there are no loops |
| `platform_in_launch` | bool | `true` | Write the [platform](#profile-names) in `launch()` |
| `profiles` | Map | Empty | [Named profiles](#record-and-playback-profiles) with names that start with `record-` |

You can set `output_dir` in the `record` section itself or in each of its profiles. `--record` without a profile name needs the value in the section. If qtiva finds no `output_dir` for one of the named profiles, it does not accept the config.

With `platform_in_launch: false` the platform is not written in `launch()`. For example, `launch("app")` is recorded instead of `launch("app", "linux")`, and `launch("app", "debug")` instead of `launch("app", "linux-debug")`. Such a script works on any platform.

### Selecting an item by index or text

`text_index_behavior` accepts the following values.

| Value | Example |
|---|---|
| `OnlyIndex` | `selectItem("combo", 2)` |
| `OnlyText` | `selectItem("combo", "Red")` |
| `TextIndex` | `selectItem("combo", "Red", 2)`. In playback, row 2 is selected and the text is checked |

If some of this data is missing, for example the item has no text, qtiva records what is available. With `OnlyText`, the [`undoCommand`](script-api.md#undocommandview-row--text-row) command is recorded as with `TextIndex`, because texts in an undo list often repeat.

### Script file name

The following substitutions are available in `script_template`.

| Substitution | Value |
|---|---|
| `{index}`, `{index:03}` | The number after the highest one in the folder. The number after the colon sets the minimum width with leading zeros: `001`, `999`, `1000`. This substitution can be used only once |
| `{date}` | `2026-12-31` |
| `{time}` | `23-59-59` |
| `{datetime}` | `2026-12-31_23-59-59` |
| `{timestamp}` | Unix time in seconds, for example `1798761599` |
| `{project}` | Project name |
| `{record_profile}` | Name of the record profile |
| `{platform}` | The system the recording runs on |

In `{project}` and `{record_profile}`, letters of Russian and other alphabets are replaced with Latin ones and spaces with `_`. Punctuation marks and other symbols, except `_` and `-`, are skipped.

Without `{index}`, a name that is already taken gets `_2`, `_3` and so on.

Put the `.js` extension in the template itself. qtiva does not add it.

## Playback: `playback`

| Field | Type | Default | What it is |
|---|---|---|---|
| `scripts` | List of paths | **Required** | Scripts, at least one. They run in order |
| `timeout` | Duration | `5s` | [How long](script-api.md#general-rules) each command waits |
| `step_delay` | Duration | `0s` | Pause before each action, so that you can follow the run |
| `show_elapsed` | bool | `false` | [Print the time](cli.md#playback-output) of each command |
| `show_app_log` | bool | `false` | [Print to the terminal](cli.md#playback-output) the output of Linux, macOS and Windows apps. The output of Android apps is not printed |
| `target_platform` | String | The system qtiva runs on | Which platform to take [app profiles](#profile-names) for: `linux`, `macos`, `windows` or `android` |
| `screenshot_dir` | Path | None | Folder for screenshots (does not work yet) |
| `profiles` | Map | Empty | [Named profiles](#record-and-playback-profiles) with names that start with `playback-` |

You can set `scripts` in the `playback` section itself or in each of its profiles. `--playback` without a profile name needs the value in the section, even if a script is given in [`--script`](cli.md#--script). If qtiva finds no `scripts` for one of the named profiles, it does not accept the config.

A duration is a string with a unit, for example `500ms`, `5s`, `1m30s`. The maximum is one hour. A number without a unit is an error. `timeout` must be at least `1ms`.

## Record and playback profiles

Names in `record.profiles` start with `record-`, and names in `playback.profiles` with `playback-`. A profile can have the [`copy_of`](#copy_of) field and all fields of the section except `profiles`. A value is looked up first in the profile itself, then in the profile from `copy_of` and in the section.

```yaml
playback:
  scripts: [scripts/smoke.js]
  profiles:
    playback-slow:
      step_delay: 1s
    playback-android-slow:
      copy_of: playback-slow
      target_platform: android
```

## `copy_of`

This field works for apps, record profiles and playback profiles. A profile can refer only to another profile from `profiles` of its section. Chains are allowed. A circular reference or a name that does not exist is an error.

| What | How it is merged |
|---|---|
| Single value | Its own if set, otherwise from the base |
| `env` | Both maps together. If names match, its own value is used |
| `args`, `scripts`, `intent_extras` | Lists and maps are not combined. If its own value is not empty, only that is used, otherwise the value from the base |
| `profiles` of an app | The profiles of both apps are used, and profiles with the same name are merged field by field |

You cannot remove a value of the base with an empty list (`args: []`): an empty list counts as not set.

In this example, `editor_demo` gets the mapping file and the profiles from `editor` but is launched with the `--demo` argument.

```yaml
apps:
  editor:
    mapping: mappings/editor.yml
    profiles:
      linux: { path: /opt/editor/bin/editor }
  editor_demo:
    copy_of: editor
    args: ["--demo"]
```

If the `linux` profile of `editor` had its own `args`, `editor_demo` would get them together with the profile. The `args` list in a profile [replaces](#command-line-arguments) the list from `apps.editor_demo`, so `--demo` would not be passed. In this case, set `args` in the `linux` profile of `editor_demo`.

```yaml
apps:
  editor:
    mapping: mappings/editor.yml
    profiles:
      linux: { path: /opt/editor/bin/editor, args: ["--verbose"] }
  editor_demo:
    copy_of: editor
    profiles:
      linux: { args: ["--demo"] }
```

## Variables: `${VAR}`

A value is looked up in the following order.

1. `env` in the app profile
2. `env` in `apps.<id>`
3. `env` in the root of the config
4. The `.env` file next to the config
5. The environment qtiva is run in

All levels except `env` of the profile are available in `mapping`. Only `env` in the root of the config, the `.env` file and the environment of qtiva are available in `output_dir`, `scripts` and `screenshot_dir`.

The following rules apply to substitution.

- In the fields of an app profile and in `args`, an unknown variable is an error. Elsewhere `${VAR}` stays as text.
- At startup, qtiva checks the profiles of all apps, including those for other platforms. Variables must also be set for the profiles that you are not using now.
- An empty `${}` or an unclosed `${` is an error.
- Variables of the config itself cannot start with `QTIVA_`.
- In `env` you can refer to variables from the outer levels: `PATH_EXTRA: "${BASE}/bin"`.
- On Linux, macOS and Windows the app itself also gets the variables from `env` and `.env`. On Android they are not passed to the app.

Substitution works in `mapping`, `path`, `apk`, `qt_libs`, `working_dir`, `args`, `architecture`, `device`, `env`, strings of `intent_extras`, `output_dir`, `scripts` and `screenshot_dir`.

## Temporary folders

| Notation | What it is |
|---|---|
| `${qtiva:run_tmp_dir}` | One folder for the whole run of qtiva |
| `${qtiva:script_tmp_dir}` | A separate folder for each script |

These substitutions work for Linux, macOS and Windows apps. They are not available to Android apps, because the folders are created on the computer and not on the device.

You can use them in `args` (in `apps.<id>` and in a profile), in `env` at all levels and in `working_dir`. In other fields they are an error.

A folder is created when an app that needs it is first launched, and is deleted at the end unless [`--keep-tmp`](cli.md#--keep-tmp) is given.

```yaml
profiles:
  linux:
    path: ${BUILD_DIR}/bin/editor
    args: ["--data-dir", "${qtiva:script_tmp_dir}/data"]
```

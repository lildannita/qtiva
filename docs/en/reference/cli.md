# Command line

```text
qtiva <config.yml> --record[-<profile>] [--keep-tmp]
qtiva <config.yml> --playback[-<profile>] [--script <file>]... [--keep-tmp]
qtiva <config.yml> --setup-editor [--lang ru|en]
qtiva <config.yml> --update-ids [--check]
qtiva --help
qtiva --version
```

Give a config and either a mode, `--record` or `--playback`, or one of the `--setup-editor` and `--update-ids` commands. The order of arguments does not matter. The first argument without `--` is the path to the [config](config.md), and the file can have any name.

Use `--version` without other arguments. `--help` can be added to any command: qtiva prints the help and does not run the command.

| Argument | What it does |
|---|---|
| `--record` | Start [recording](record.md) with the `record` profile |
| `--record-<name>` | Start recording with the `record-<name>` [profile](config.md#record-and-playback-profiles) from `record.profiles` |
| `--playback` | Start [playback](#playback-output) with the `playback` profile |
| `--playback-<name>` | Start playback with the `playback-<name>` [profile](config.md#record-and-playback-profiles) from `playback.profiles` |
| [`--script <file>`](#--script) | **Only with `--playback`.** Run this script instead of the `scripts` list of the profile |
| [`--keep-tmp`](#--keep-tmp) | Do not delete temporary folders at the end |
| [`--setup-editor`](#--setup-editor) | Create the files that let an editor suggest commands, ids and config fields |
| `--lang ru\|en` | **Only with `--setup-editor`.** Language of the hints, [selected automatically](#--setup-editor) by default |
| [`--update-ids`](#--update-ids) | Update only the list of ids for the hints |
| `--check` | **Only with `--update-ids`.** Check the list of ids and change nothing |
| `--help`, `-h` | Print a short help |
| [`--version`, `-V`](#--version) | Print the version of qtiva |

## `--version`

In a terminal, qtiva prints a logo, its version, the system, the Qt version it is built with and the Qt versions it has found agent packs for. If the window is narrow, the logo is not printed.

When the output goes to a file or another program, qtiva prints one line, for example `qtiva 0.1.1`.

## `--script`

- For several scripts, give the flag several times: `--script a.js --script b.js`. They run in this order.
- The scripts from `--script` completely replace [`scripts`](config.md#playback-playback) of the selected profile.
- A relative path is resolved from the current folder.
- The profile must still exist. The `playback` profile exists only if `scripts` in the `playback` section is set and not empty.
- The next argument is always taken as a path, even if it starts with `--`.

## `--keep-tmp`

The [temporary folders](config.md#temporary-folders) `${qtiva:run_tmp_dir}` and `${qtiva:script_tmp_dir}` are normally deleted at the end. With this flag they are kept, and the last line printed is their path: `Temporary directories are kept: <path>`. If the folders were not needed, they are not created and nothing is printed.

## `--setup-editor`

This command creates the files that an [editor](#what-an-editor-needs) uses to show hints. It does not launch apps and does not need agent packs. The following files appear next to the config.

| File | What it contains |
|---|---|
| `jsconfig.json` | JavaScript project settings for the editor |
| `.qtiva/qtiva.d.ts` | Script commands with descriptions |
| `.qtiva/ids-<config>.d.ts` | Ids from the [mapping files](mapping.md) of all apps in the config |
| `.qtiva/qtiva.schema.json` | Fields of `qtiva.yml` |
| `.qtiva/mapping.schema.json` | Fields of mapping files |

- After you update qtiva, run the command again. The files in `.qtiva/` are overwritten.
- An existing `jsconfig.json` is not changed. If it does not mention `.qtiva`, the command prints what to add to `include`.
- If the `.qtiva/` folder exists, recording updates the list of ids by itself after it saves a script.
- The editor suggests ids but does not treat an unknown id as an error.
- On the first run, qtiva chooses Russian or English by the system language and remembers the choice. To change the language of the descriptions, use `--lang`.
- Variables that only profiles need may be left unset. The command reads only the paths to mapping files from the config.

The command does not change the config or the mapping files. To get hints there too, put the line it prints at the beginning of the file. This is the line for the config.

```yaml
# yaml-language-server: $schema=.qtiva/qtiva.schema.json
```

Mapping files have their own line. The path in it is relative to the folder of the mapping file.

```yaml
# yaml-language-server: $schema=../.qtiva/mapping.schema.json
```

### What an editor needs

| Editor | Scripts | YAML |
|---|---|---|
| VS Code, VSCodium, Cursor | Nothing | The YAML extension by Red Hat |
| Zed | Nothing | Nothing |
| WebStorm | Nothing | Set the schema in the settings |
| Neovim, Emacs, Helix | The `typescript-language-server` language server | The `yaml-language-server` language server |
| Qt Creator | The `typescript-language-server --stdio` language server | The `yaml-language-server --stdio` language server |

The schema does not check whether a variable from [`${VAR}`](config.md#variables-var) is set or whether the name in [`copy_of`](config.md#copy_of) exists. qtiva checks this when it starts.

## `--update-ids`

This command rebuilds `.qtiva/ids-<config>.d.ts` from the mapping files and does not change the other files. Run it after you edit a mapping file by hand. Recording updates the list automatically. The `.qtiva/` folder must already exist. `--setup-editor` creates it.

With `--check` the file is not changed. If the ids in it differ from those in the mapping files, the command prints the missing and extra ids and exits with code 1.

```text
[qtiva] .qtiva/ids-qtiva.d.ts is out of date
[qtiva] Missing: file_list, save_button
[qtiva] Extra: old_button
[qtiva] To update: qtiva qtiva.yml --update-ids
```

- If `.qtiva/` is stored in Git, you can run this check in CI next to the code style check. It does not need apps, agent packs or a screen.
- Only ids are compared. Command descriptions and schemas are not checked.
- An error in a mapping file, for example a repeated id, also gives code 1.
- If there is no mapping file yet, the command prints `No mapping file yet`. This is not an error.

## Argument errors

qtiva does not start in the following cases.

- No config or mode
- Two modes
- An empty profile name (`--record-`, `--playback-`)
- `--script` without a value or together with `--record`
- `--lang` without `ru` or `en`
- `--setup-editor` or `--update-ids` together with a mode, `--script`, `--keep-tmp` or each other
- `--check` without `--update-ids`
- An unknown argument with `--` or a second argument without `--`

## Exit codes

| Mode | 0 | 1 |
|---|---|---|
| `--playback` | All scripts passed | At least one failed |
| `--record` | The recording is finished and saved | The recording was canceled or not saved |
| `--setup-editor` | The files are created | A file could not be written |
| `--update-ids` | The list of ids is updated | There is no `.qtiva/` folder or the file could not be written |
| `--update-ids --check` | The ids match | There is no `.qtiva/` folder or the ids differ |

qtiva also returns code 1 if the work did not start.

- In any mode: an error in the arguments or the config.
- In recording and playback: there are no [agent packs](environment.md#agent-packs).
- In playback: a script file does not exist.
- In recording and in the `--setup-editor` and `--update-ids` commands: an error in a mapping file. In playback, the mapping file is read in `launch()`, so only the script that launches this app fails.

If the recording was saved but the list of ids for the editor could not be updated, a warning is printed. The code stays 0.

## Playback output

Everything is printed to stderr.

- For each script, qtiva prints that it has started, and then whether it passed or failed and why.
- If you turn on `show_elapsed` in the [`playback`](config.md#playback-playback) section of the config, qtiva prints the name, the object id, the app and the time for each successful command. The commands `sleep`, `setDefaultTimeout`, `getEnv`, `setEnv` and `unsetEnv` do not count as steps and are not printed.
- If you turn on `show_app_log` there too, the output of the apps themselves is also printed. These lines start with `[qtiva | <app>]`.
- A report is printed at the end: how many scripts passed and failed, the total time, the number of steps and the time of each script. For failed scripts it shows the command, the object, the script line and the reason.

In this example, `show_elapsed` and `show_app_log` are on. The first script passed, and the second one failed on a check. Part of the output is replaced with `...`, and the `═` rulers are shortened.

```text
[qtiva] Running script scripts/open.js
[qtiva]  ✓ launch (editor) · 0.413 s
[qtiva]  ✓ use (editor) · 0.000 s
[qtiva | editor] Opening notes.txt
[qtiva]  ✓ buttonClick @ open_button (editor) · 0.027 s
...
[qtiva] Script scripts/open.js passed
[qtiva] Running script scripts/save.js
...
[qtiva] ✗ Script scripts/save.js failed: Verification failed for 'status': ...
══════════════════════════════════════════════════
  qtiva · playback session report
══════════════════════════════════════════════════

  Session summary
   ├─ scripts ............ 2
   ├─ passed ............. 1
   ├─ failed ............. 1
   └─ total elapsed ...... 6.214 s

  Scripts
   ├─ ✓  [1] scripts/open.js        5 steps · 0.618 s
   └─ ✗  [2] scripts/save.js        4 steps · 5.594 s
          └─ verify @ status (editor), line 5:
             Verification failed for 'status': property 'text' is "Open" (QString), expected "Saved" (string)

  Session result: FAILED (1 of 2 scripts did not pass)
══════════════════════════════════════════════════
```

If playback did not start, a `qtiva · session error` frame with the reason is printed instead of the report.

A failed script does not stop the others.

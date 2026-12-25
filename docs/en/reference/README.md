# qtiva reference

| Section | What it covers |
|---|---|
| [Command line](cli.md) | Running qtiva, arguments, exit codes and terminal output |
| [Configuration](config.md) | Fields of `qtiva.yml`, defaults and variable substitution |
| [Mapping files](mapping.md) | Object ids and paths to objects |
| [JavaScript commands](script-api.md) | Functions and constants for test scripts |
| [Recording a script](record.md) | The record panel and the actions that get into a script |
| [Run environment](environment.md) | Environment variables, how qtiva finds agents and running on Android |

[Building qtiva](../building.md) and its [limitations](../limitations.md) have their own pages. If you are new to qtiva, start with the [first test](../getting-started.md).

## How it fits together

1. `qtiva.yml` lists the apps, their launch profiles and mapping files.
2. `qtiva qtiva.yml --record` opens the record panel. qtiva writes the actions to a JavaScript script and adds new objects to the mapping file.
3. `qtiva qtiva.yml --playback` runs the scripts and prints a report to the terminal. Exit code `0` means that all scripts passed.

## Minimal example

In this example, the `qtiva.yml` config links the `editor` app to a mapping file and a script.

```yaml
project: demo

apps:
  editor:
    mapping: mappings/editor.yml
    profiles:
      linux:
        path: ${BUILD_DIR}/bin/editor
      macos:
        path: ${BUILD_DIR}/bin/editor

record:
  output_dir: scripts

playback:
  scripts:
    - scripts/open_file.js
```

The `mappings/editor.yml` file sets the path to a button.

```yaml
- id: open_button
  path: "MainWindow/toolBar/openButton"
```

The `scripts/open_file.js` script clicks the button and checks that it is disabled after the click.

```js
let editor = launch("editor");
use(editor);

buttonClick("open_button");
verify("open_button", "enabled", false);

close(editor);
```

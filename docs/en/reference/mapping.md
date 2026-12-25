# Mapping files

A mapping file links a short identifier (`id`) from a script to the path to an object in the app. The path to the file is set in [`apps.<id>.mapping`](config.md#app-appsid). Several apps can use one file, for example through [`copy_of`](config.md#copy_of). In this case they share the ids.

```yaml
- id: open_button
  path: "MainWindow/toolBar/openButton"
  description: "Open"

- id: file_list
  path: "MainWindow/centralWidget/fileList"
```

| Field | Required | Rules |
|---|---|---|
| `id` | **Yes** | Latin letters, digits and `_`, does not start with a digit, at most 128 characters, unique in the file |
| `path` | **Yes** | Not empty, without `/` at the beginning or the end and without `//` |
| `description` | No | Any text, does not affect how things work |

Other fields are an error. Several ids can have the same `path`.

## How a path is built

A path consists of the names of the object and all its parents, from the topmost object to the one you need. The name of each of them is chosen as follows.

- If the object has an `objectName`, it is used.
- If there is no `objectName`, the class name is used, for example `QPushButton` or `QQuickRectangle`.
- If one parent has several objects with the same name, the second one and those after it get a number: `QPushButton`, `QPushButton_1`, `QPushButton_2`.

The number depends on the order of objects in the app. If you add or remove a neighboring object without an `objectName`, the path may point to another object. So, if you can change the app, set `objectName` for the objects you need in tests and for their parents.

## Who writes the file

During recording, an entry for each new object is added to the end of the mapping file. Existing entries do not change. If the file or the folders on the path to it do not exist, they are created.

If the path of an object is already in the file, recording uses its id. If the file has several identical paths, the first one is used.

## Editing by hand

You can change a mapping file by hand. qtiva keeps your changes when you record again.

- You can change or add a `description` to any entry to make the file easier to read. It does not affect how scripts work.
- You can replace an `id` with a clearer one. Replace it in all scripts that use it too, then update the editor hints with [`--update-ids`](cli.md#--update-ids).

For example, after recording, a button without a text and an `objectName` got this entry.

```yaml
- id: obj_QToolButton_1
  path: "MainWindow/toolBar/QToolButton_1"
```

After the edit it is clear which button this is.

```yaml
- id: save_button
  path: "MainWindow/toolBar/QToolButton_1"
  description: "Save button on the toolbar"
```

## How an id is made

1. For buttons, check boxes and menu items, the id is made from the text: `Open` -> `Open`, `Сохранить как` -> `Soxranit_kak`. The case is kept.
2. For other objects and objects without a text, the last part of the [path](#how-a-path-is-built) is used with the `obj_` prefix.
   - If the object has an `objectName`, the id is made from it, for example `obj_fileList`.
   - If there is no `objectName`, the id is made from the class name and the number, if the path has one, for example `obj_QListView` or `obj_QListView_1`.
3. If an object first got into a script through the [verification panel](record.md#verification-panel), its id is always made from the last part of the path, even if it is a button with a text.
4. Russian letters are converted to Latin ones by GOST 7.79-2000 (system B), and letters of other alphabets by a general replacement table.
5. Spaces and the symbols `-`, `.`, `/`, `\` become `_`. Other punctuation marks and symbols are skipped. Several `_` in a row are merged into one, and those at the beginning and the end are removed. If an id starts with a digit, `_` is put before it.
6. A long id is cut to 64 characters.
7. An id that is already taken gets a number: `Open_2`, `Open_3`.

The text an id is made from goes to `description` in full. Ids like `obj_...` usually have no description.

## When the file is read

- In playback, qtiva reads the file when the app that uses it is launched for the first time. If the file does not exist, [`launch()`](script-api.md#launchappid-profile-timeout---app) fails. The files of other apps are not read.
- In recording, qtiva reads the files of all apps at the beginning of the session. A file that does not exist is treated as empty.

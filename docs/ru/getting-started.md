# Первый тест с qtiva

В этом руководстве вы соберёте qtiva вместе с тестовым приложением `widgets_app` и запишете первый тест. Он нажмёт кнопку и проверит текст. Затем вы запустите тест и посмотрите отчёт.

Команды в руководстве рассчитаны на Linux и macOS.

## 1. Соберите qtiva и тестовые приложения

Понадобятся CMake 3.21 или новее, Ninja, компилятор с поддержкой C++17, Python 3, Rust и Qt. Для первого теста подойдёт одна из проверенных версий Qt: 5.15, 6.5 или 6.8.

Замените `/path/to/Qt` на путь к установке Qt. Это папка, в которой лежат `bin` и `lib`.

```bash
git clone --recurse-submodules https://github.com/lildannita/qtiva.git
cd qtiva

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="/path/to/Qt" \
  -DQTIVA_BUILD_TEST_APPS=ON
cmake --build --preset release
```

| Что собрано | Где искать |
|---|---|
| Программа qtiva | `builds/release/bin/qtiva` |
| Агенты, которые qtiva загружает в приложения | `builds/release/packs/` |
| Тестовые приложения, включая `widgets_app` | `builds/release/test_apps/` |

Найдите собранный `widgets_app` и запомните его путь. Если найдено несколько файлов, выберите тот, который соответствует вашей версии Qt и платформе.

```bash
find builds/release/test_apps -type f -name widgets_app
```

[Требования и настройки сборки](building.md)

## 2. Опишите приложение

В корне репозитория добавьте программу qtiva в `PATH` и создайте временную папку для конфига и записи.

```bash
export PATH="$PWD/builds/release/bin:$PATH"
mkdir -p tmp/first-test
cd tmp/first-test
```

Остальные команды выполняйте в этом же терминале. `PATH` изменён только в нём.

Создайте здесь `qtiva.yml`. В профиле для своей системы укажите после `${ROOT}/` путь, найденный на первом шаге. Переменная `ROOT` ведёт из папки с конфигом в корень репозитория.

```yaml
project: demo

env:
  ROOT: ../..

apps:
  widgets_app:
    mapping: mappings/widgets_app.yml
    profiles:
      linux:
        path: ${ROOT}/builds/release/test_apps/qt-<версия>/<платформа-linux>/bin/widgets_app
      macos:
        path: ${ROOT}/builds/release/test_apps/qt-<версия>/<платформа-macos>/bin/widgets_app

record:
  output_dir: scripts
  platform_in_launch: false

playback:
  scripts: [scripts/first_test.js]
  show_elapsed: true
```

## 3. Запишите тест

```bash
qtiva qtiva.yml --record
```

Откроется панель записи.

1. Откройте [панель приложений](reference/record.md#панель-приложений), выберите `widgets_app` и нажмите **Launch**. Откроется окно приложения.
2. В приложении на вкладке **Buttons** нажмите кнопку **Push**. Внизу окна, в строке **Last event**, появится `buttonsPush: clicked (1)`.
3. Откройте [панель верификации](reference/record.md#панель-верификации) и щёлкните в приложении по тексту `buttonsPush: clicked (1)`. В панели появятся свойства этой надписи.
4. Отметьте свойство `text` и нажмите **Accept Selection**.
5. Нажмите **Complete** и подтвердите сохранение. Приложение закроется.

Найдите новый сценарий в папке `scripts` и переименуйте его в `first_test.js`. Это имя указано в `playback.scripts`.

Получится примерно такой сценарий.

```js
let widgets_app = launch("widgets_app");

use(widgets_app);
buttonClick("Push");
verify("obj_lastEvent", "text", "buttonsPush: clicked (1)");

close(widgets_app);
```

Сценарий нажимает **Push** и проверяет значение свойства `text` у строки **Last event**. `Push` и `obj_lastEvent` - имена, по которым сценарий находит кнопку и строку. qtiva сохраняет эти имена и пути к объектам в файле `mappings/widgets_app.yml`. Если объект переместится, его путь можно обновить в этом [маппинг-файле](reference/mapping.md).

## 4. Запустите тест

```bash
qtiva qtiva.yml --playback
```

qtiva запустит приложение, нажмёт **Push**, проверит текст и закроет окно. Отчёт появится в терминале, последняя строка показывает общий результат.

```text
[qtiva]  ✓ launch (widgets_app) · 0.413 s
[qtiva]  ✓ use (widgets_app) · 0.000 s
[qtiva]  ✓ buttonClick @ Push (widgets_app) · 0.027 s
...
  Session result: PASSED (1 of 1 scripts passed)
```

> [!TIP]
> Если хотите проследить за действиями на экране, добавьте `step_delay: 1s` в секцию [`playback`](reference/config.md#воспроизведение-playback). qtiva будет делать паузы между действиями.

## 5. Найдите причину ошибки в отчёте

Чтобы увидеть отчёт о неудачной проверке, замените в вызове `verify` текст `clicked (1)` на `clicked (2)` и повторите команду запуска.

```text
verify @ obj_lastEvent (widgets_app), line 5:
   Verification failed for 'obj_lastEvent': property 'text' is "buttonsPush: clicked (1)" (QString), expected "buttonsPush: clicked (2)" (string)
```

В отчёте видны команда, строка сценария и оба значения. Приложение показало `clicked (1)`, а сценарий ожидал `clicked (2)`. Верните `clicked (1)` и запустите тест ещё раз.

## 6. Включите подсказки в редакторе

```bash
qtiva qtiva.yml --setup-editor
```

Откройте папку `tmp/first-test` в VS Code. При редактировании сценария появятся подсказки с командами qtiva, их описаниями и именами объектов.

[Настройка подсказок в редакторе](reference/cli.md#--setup-editor)

## Подключите своё приложение

1. Соберите агент для той же мажорной и минорной версии Qt, что у приложения. Для этого добавьте [путь к нужной Qt](building.md#пути-к-qt) в `QTIVA_AGENT_QT_DIRS`. Несколько путей разделяются знаком `;`.
2. Добавьте приложение в `apps`. Укажите в `path` путь к исполняемому файлу относительно папки с `qtiva.yml`. Если на macOS приложение собирается в пакет `.app`, укажите файл внутри него, например `Editor.app/Contents/MacOS/Editor`.
3. Если можете менять приложение, задайте объектам понятные имена через `objectName`. Тогда [пути](reference/mapping.md#как-строится-путь) в маппинг-файле будут понятнее и не изменятся, когда рядом появятся новые объекты.

Перед запуском проверьте [ограничения](limitations.md), в том числе требования к библиотекам Qt.

- [Запись сценариев](reference/record.md)
- [Команды JavaScript](reference/script-api.md)
- [Конфигурация приложений и профилей](reference/config.md)
- [Весь справочник](reference/README.md)

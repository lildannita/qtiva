# Справочник qtiva

| Раздел | Что в нём искать |
|---|---|
| [Командная строка](cli.md) | Запуск qtiva, параметры, коды завершения и вывод в терминале |
| [Конфигурация](config.md) | Поля `qtiva.yml`, значения по умолчанию и подстановка переменных |
| [Маппинг-файлы](mapping.md) | Идентификаторы объектов и пути к ним |
| [Команды JavaScript](script-api.md) | Функции и константы для тестовых сценариев |
| [Запись сценария](record.md) | Панель записи и действия, которые попадают в сценарий |
| [Окружение запуска](environment.md) | Переменные окружения, поиск агентов и запуск на Android |

Отдельно описаны [сборка qtiva](../building.md) и [ограничения](../limitations.md). Если вы ещё не работали с qtiva, начните с [первого теста](../getting-started.md).

## Как всё связано

1. В `qtiva.yml` перечислены приложения, их профили запуска и маппинг-файлы.
2. Команда `qtiva qtiva.yml --record` открывает панель записи. qtiva записывает действия в сценарий на JavaScript и добавляет новые объекты в маппинг-файл.
3. Команда `qtiva qtiva.yml --playback` запускает сценарии и выводит отчёт в терминал. Код завершения `0` означает, что все сценарии прошли.

## Минимальный пример

В примере конфигурация `qtiva.yml` связывает приложение `editor` с маппинг-файлом и сценарием.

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

В файле `mappings/editor.yml` задан путь к кнопке.

```yaml
- id: open_button
  path: "MainWindow/toolBar/openButton"
```

Сценарий `scripts/open_file.js` нажимает кнопку и проверяет, что после нажатия она недоступна.

```js
let editor = launch("editor");
use(editor);

buttonClick("open_button");
verify("open_button", "enabled", false);

close(editor);
```

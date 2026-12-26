<p align="center">
  <img src="docs/images/qtiva-banner.svg" width="1200" height="288" alt="qtiva">
</p>

<h1 align="center">qtiva · Автоматизация тестирования GUI в Qt</h1>

<p align="center">
  <a href="https://github.com/lildannita/qtiva/releases"><img src="docs/images/badge-release.svg" width="112" height="26" alt="Release · 0.1.1"></a>
  <a href="#сборка"><img src="docs/images/badge-implementation.svg" width="180" height="26" alt="Реализация · C++ · Rust"></a>
  <a href="LICENSE"><img src="docs/images/badge-license.svg" width="142" height="26" alt="Лицензия · GPL-3.0"></a>
</p>

<p align="center">
  <a href="#поддержка"><img src="docs/images/badge-qt.svg" width="130" height="26" alt="Qt · 5.15 / 6.5 / 6.8"></a>
  <a href="#поддержка"><img src="docs/images/badge-toolkits.svg" width="222" height="26" alt="Для GUI на · QtWidgets / QtQuick"></a>
  <a href="docs/ru/reference/script-api.md"><img src="docs/images/badge-scripting.svg" width="160" height="26" alt="Сценарии · JavaScript"></a>
</p>

<p align="center">
  <a href="#поддержка"><img src="docs/images/badge-linux.svg" width="257" height="26" alt="Linux · Поддерживается"></a><br>
  <a href="#поддержка"><img src="docs/images/badge-macos.svg" width="257" height="26" alt="macOS · Поддерживается"></a><br>
  <a href="#поддержка"><img src="docs/images/badge-android.svg" width="257" height="26" alt="Android · Поддерживается"></a><br>
  <a href="#поддержка"><img src="docs/images/badge-windows.svg" width="257" height="26" alt="Windows · Требуется проверка"></a>
</p>

<p align="center">
  <a href="README.md">English</a> | <b>Русский</b>
</p>

<p align="center">
  <b><a href="docs/ru/getting-started.md">Первый тест</a></b> · <a href="#сборка">Сборка</a> · <a href="#использование">Использование</a> · <a href="docs/ru/reference/README.md">Справочник</a>
</p>

qtiva записывает ваши действия в приложении на Qt и сохраняет их как сценарий на JavaScript. Чтобы добавить проверку, выберите элемент интерфейса и отметьте нужные свойства прямо во время записи.

При воспроизведении сценария qtiva имитирует щелчки мыши, нажатия клавиш и касания экрана. Так можно проверить, как приложение реагирует на действия пользователя.

## Пример теста

Проверим, как конвертер переводит температуру из градусов Цельсия в градусы Фаренгейта. Запишем действия для одного значения, а затем добавим цикл, чтобы проверить сразу три.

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

Для каждой пары значений функция `checkTemperature` выполняет три команды.

1. `setText` ждёт, пока поле ввода станет доступным, и переводит на него фокус. Затем удаляет прежний текст и набирает новое значение, как с клавиатуры.
2. `buttonClick` нажимает кнопку пересчёта температуры.
3. `verify` ждёт, пока в поле результата появится ожидаемая температура, например `32 °F`. Если время ожидания истечёт, qtiva укажет в отчёте строку сценария, ожидаемое и фактическое значения.

Сценарии выполняет встроенный движок JavaScript (ES2016). Можно писать свои функции, использовать циклы и обрабатывать исключения. Все команды qtiva доступны без импорта.

[Записать первый тест на примере приложения из репозитория](docs/ru/getting-started.md)

## Возможности

| Возможность | Как это работает |
| --- | --- |
| Работа с интерфейсом | В сценарии можно вводить текст, выбирать строки в таблице, открывать меню и проверять свойства объектов Qt |
| Поиск объектов по имени | Пути к объектам хранятся в [отдельном файле](docs/ru/reference/mapping.md). Если элемент переместился, достаточно изменить его путь в одном месте |
| Несколько приложений в одном тесте | Один сценарий может управлять приложениями на разных устройствах, например на компьютере и телефоне с Android |
| Запуск из командной строки | qtiva выводит отчёт в терминал. В CI результат тестов можно определить по коду завершения |

## Поддержка

qtiva тестирует приложения на QtWidgets и QtQuick. Менять исходный код приложения не нужно.

Поддерживаются Linux, macOS и Android. На Windows требуется дополнительная проверка.

При запуске приложения qtiva загружает в него агент - библиотеку, которая находит объекты, записывает действия и выполняет команды сценария.

> [!IMPORTANT]
> Приложение должно использовать динамические библиотеки Qt. У агента и приложения должны совпадать мажорная и минорная версии Qt. Например, для Qt 6.8.5 нужен агент для Qt 6.8.

Сборка qtiva и агентов проверена с Qt 5.15, 6.5 и 6.8. Одна программа `qtiva` может работать с агентами для всех трёх версий.

[Ограничения по платформам и интерфейсам](docs/ru/limitations.md)

## Сборка

Для сборки нужны CMake 3.21 или новее, Ninja, компилятор с поддержкой C++17, Python 3, [Rust](https://rustup.rs) и Qt.

### Linux и macOS

В этом примере соберём qtiva с агентами для Qt 5.15, 6.5 и 6.8. В `QTIVA_AGENT_QT_DIRS` перечислите через `;` папки своих установок Qt, в каждой из них лежат `bin` и `lib`. Для одной версии достаточно одного пути. Можно указать и [общую папку с установками](docs/ru/building.md#пути-к-qt).

```bash
git clone --recurse-submodules https://github.com/lildannita/qtiva.git
cd qtiva

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="$HOME/Qt/Qt-5.15;$HOME/Qt/Qt-6.5;$HOME/Qt/Qt-6.8"
cmake --build --preset release
```

Программа qtiva появится в `builds/release/bin/qtiva`, а агенты в `builds/release/packs/`. При запуске приложения qtiva сама выберет подходящий агент.

### Агенты для Android

Для агентов Android нужны Android SDK, Android NDK, JDK 17 и Qt для Android. Добавьте путь к этой Qt в `QTIVA_AGENT_QT_DIRS` и включите `QTIVA_BUILD_ANDROID_AGENTS`.

В этом примере к трём агентам для компьютера добавим агент для Qt 6.8 на Android x86_64.

```bash
desktop="$HOME/Qt/Qt-5.15;$HOME/Qt/Qt-6.5;$HOME/Qt/Qt-6.8"
android="$HOME/Qt/Qt-6.8-Android-x86_64"

cmake --preset release \
  -DQTIVA_AGENT_QT_DIRS="$desktop;$android" \
  -DQTIVA_BUILD_ANDROID_AGENTS=ON \
  -DQTIVA_ANDROID_ABIS=x86_64
cmake --build --preset release
```

[Модули Qt, настройки CMake и пресеты](docs/ru/building.md) · [Подготовка окружения для Android](docs/ru/reference/environment.md#android)

## Использование

Чтобы запускать qtiva из любой папки, добавьте `builds/release/bin` в `PATH` текущего терминала. Выполните первую команду в корне репозитория qtiva, затем перейдите в папку своего проекта.

```bash
export PATH="$PWD/builds/release/bin:$PATH"
cd /path/to/converter
```

### 1. Опишите приложение

Создайте файл `qtiva.yml` в папке проекта. Имя может быть любым, путь к файлу передаётся в команде. В примере для конвертера заданы два профиля запуска. qtiva выберет профиль для вашей системы. В поле `path` укажите путь к исполняемому файлу относительно папки, в которой находится `qtiva.yml`.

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

### 2. Запишите действия и проверку

```bash
qtiva qtiva.yml --record
```

1. Откройте [панель приложений](docs/ru/reference/record.md#панель-приложений), выберите `converter` и нажмите **Launch**.
2. Введите `0` и нажмите кнопку пересчёта температуры.
3. Откройте [панель верификации](docs/ru/reference/record.md#панель-верификации). В окне конвертера щёлкните по результату `32 °F`.
4. Отметьте свойство `text` и нажмите **Accept Selection**.
5. Нажмите **Complete** и подтвердите сохранение.

qtiva сохранит сценарий в папке `scripts`. По умолчанию в имя файла входят дата и порядковый номер. Переименуйте файл в `temperature.js`, как указано в секции `playback` конфигурации.

Имена объектов и пути к ним qtiva запишет в `mappings/converter.yml`. В [примере](#пример-теста) мы назвали объекты `celsiusInput`, `convertButton` и `fahrenheitLabel`. Если хотите использовать те же имена, замените их и в этом файле, и в сценарии.

### 3. Запустите тест

```bash
qtiva qtiva.yml --playback
```

В терминале вы увидите, какие тесты прошли и где возникли ошибки. Если включить [`show_elapsed`](docs/ru/reference/config.md#воспроизведение-playback), как в примере выше, qtiva также покажет время выполнения каждой команды.

> [!TIP]
> Чтобы включить подсказки для команд и имён объектов в VS Code, выполните `qtiva qtiva.yml --setup-editor` и откройте папку с конфигурацией.

## Документация

- [Первый тест с приложением из репозитория](docs/ru/getting-started.md)
- [Панель записи](docs/ru/reference/record.md)
- [Команды JavaScript](docs/ru/reference/script-api.md)
- [Настройки приложений, записи и воспроизведения](docs/ru/reference/config.md)
- [Командная строка и коды завершения](docs/ru/reference/cli.md)

## Лицензия

[GPL-3.0](LICENSE)

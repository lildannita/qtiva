# Окружение запуска

## Переменные окружения при запуске

| Переменная | Что делает |
|---|---|
| `QTIVA_PACKS_DIR` | Задаёт папку, в которой лежат [пакеты агентов](#пакеты-агентов). Другие места не просматриваются |
| `QTIVA_DEBUG=1` | Включает подробный лог самой qtiva и агента. Лог агента идёт в вывод тестируемого приложения, при воспроизведении его видно, если в конфиге включить [`show_app_log`](config.md#воспроизведение-playback). На Android лог агента не включается |
| `QT_LOGGING_RULES` | Включает лог по категориям, например `qtiva.app.*=true` |
| `RUST_LOG` | Включает лог части на Rust, например `debug` |
| `ANDROID_HOME`, `ANDROID_SDK`, `ANDROID_SDK_ROOT` | Задают папку Android SDK. Достаточно одной переменной |

Имена с префиксом `QTIVA_` зарезервированы. Такие переменные нельзя задавать в [конфиге](config.md#переменные-var) и через [`setEnv()`](script-api.md#setenvname-value).

## Пакеты агентов

Пакет агента (pack) предназначен для одной версии Qt, платформы и архитектуры. Его имя имеет вид `qtiva-pack-<платформа>-<архитектура>-qt<major><minor>/`. В пакет входят библиотека агента, описание `manifest.toml` и папка `lib/` с библиотеками Qt. qtiva выбирает пакет по версии Qt тестируемого приложения.

qtiva проверяет места по порядку и берёт пакеты только из первого найденного.

1. `QTIVA_PACKS_DIR`, если задана. Если такой папки нет, это ошибка.
2. Папка `packs` рядом с папкой, в которой лежит исполняемый файл qtiva. Например, для `builds/release/bin/qtiva` это `builds/release/packs`.
3. Системные папки из таблицы, все вместе.

| Система | Папки |
|---|---|
| Linux | `/usr/local/share/qtiva/packs`, `/usr/share/qtiva/packs` |
| macOS | `~/Library/Application Support/qtiva/packs`, `/Library/Application Support/qtiva/packs` |
| Windows | `%LOCALAPPDATA%\qtiva\packs`, `%ProgramData%\qtiva\packs` |

После обычной [сборки](../building.md#что-появится-в-папке-сборки) пакеты уже лежат в папке `packs` рядом с `bin`, настраивать ничего не нужно.

## Android

Для запуска нужны следующие компоненты и настройки.

- Android SDK с `platform-tools` (`adb`) и `build-tools` (`aapt2`, `zipalign`, `apksigner`). qtiva ищет его по переменным `ANDROID_HOME`, `ANDROID_SDK` и `ANDROID_SDK_ROOT`, затем в стандартной папке (`~/Android/Sdk`, `~/Library/Android/sdk`, `%LOCALAPPDATA%\Android\Sdk`). Из `build-tools` берётся самая новая версия.
- `patchelf` в `PATH`.
- Java для `apksigner`.
- Ключ `~/.android/debug.keystore` с паролем `android`. Он нужен, потому что qtiva добавляет в APK агент и подписывает файл заново. Такой ключ создают Android Studio и сборка через Gradle. Другой путь указать нельзя.
- [Пакеты агентов](../building.md#настройки-cmake) для Android.

Если [`device`](config.md#профиль-android) в конфиге не указан, должно быть подключено ровно одно устройство.

> [!WARNING]
> Данные приложения на устройстве пропадут. qtiva удаляет приложение вместе с данными перед установкой и после закрытия.


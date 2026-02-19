# qtiva — Архитектурный документ

## Содержание

1. [Резюме архитектуры](#1-резюме-архитектуры)
2. [Принятые технические решения](#2-принятые-технические-решения)
3. [Диаграмма модулей](#3-диаграмма-модулей)
4. [Описание модулей](#4-описание-модулей)
5. [IPC-протокол: daemon ↔ agent](#5-ipc-протокол-daemon--agent)
6. [YAML-схема конфигурации](#6-yaml-схема-конфигурации)
7. [Маппинг-файл](#7-маппинг-файл)
8. [JS API скриптов](#8-js-api-скриптов)
9. [Интеграция Rust ↔ C++ (flapigen)](#9-интеграция-rust--c-flapigen)
10. [Кроссплатформенная инъекция](#10-кроссплатформенная-инъекция)
11. [Поддержка нескольких версий Qt](#11-поддержка-нескольких-версий-qt)
12. [Пошаговый план реализации](#12-пошаговый-план-реализации)
13. [CI (GitHub Actions)](#13-ci-github-actions)
14. [Безопасность и best practices](#14-безопасность-и-best-practices)
15. [Открытые вопросы и риски](#15-открытые-вопросы-и-риски)
16. [Первые шаги](#16-первые-шаги)

---

## 1. Резюме архитектуры

**qtiva** — кроссплатформенный open-source инструмент для неинвазивного тестирования GUI-приложений на Qt (QtWidgets и QtQuick). Является полной переработкой проекта QtAda с расширением функциональности.

Архитектура строится на разделении на два основных runtime-компонента: **system-daemon** и **agent**. System-daemon — это основной процесс, управляющий жизненным циклом тестирования: парсинг конфигурации, запуск тестируемых приложений с инъекцией, выполнение JS-сценариев, отображение панели записи. Agent — разделяемая библиотека (.so/.dylib/.dll), внедряемая в тестируемое приложение через платформо-специфичный механизм инъекции. Agent перехватывает события Qt через qthooks, записывает действия пользователя и выполняет команды daemon (клики, ввод текста, верификация).

Связь между daemon и agent осуществляется через QtRemoteObjects с уникальным адресом на каждое тестируемое приложение. Это обеспечивает изоляцию каналов и поддержку мульти-приложенческих сценариев — один скрипт может управлять несколькими приложениями одновременно.

Вся работа с файлами (конфигурация, маппинг, генерация сценариев) инкапсулирована в Rust и интегрирована в C++ через flapigen-rs. Rust обеспечивает парсинг YAML-конфигурации, валидацию, анализ бинарных зависимостей, репак APK и формирование команд запуска. C++ работает только с данными в памяти, передавая и получая структуры через FFI-границу.

Проект поддерживает тестирование приложений, собранных с Qt 5.15, 6.2, 6.5 и 6.8 на Linux, macOS, Windows и Android.

---

## 2. Принятые технические решения

| # | Решение | Выбор | Обоснование |
|---|---------|-------|-------------|
| 1 | Qt для system-daemon | **Qt 6.8 LTS** | Зрелый LTS (1.5+ года, патчи), поддержка до 2027–2028, улучшения QtRemoteObjects/QProcess |
| 2 | Стандарт C++ | **C++17** | Максимальная совместимость агента с любыми приложениями, стабильность NDK 25.2, знакомый стандарт |
| 3 | IPC мульти-приложений | **Уникальный адрес на приложение** | Изоляция каналов, естественный маппинг QtRemoteObjects Source/Replica, простота |
| 4 | Конфигурация | **Один YAML-файл на проект** | Простота, всё в одном месте. Override — на будущее |
| 5 | Формат маппинга | **YAML для пользователя, JSON внутри** | Комментарии для пользователя, QJsonDocument без зависимостей в агенте |
| 6 | APK-репакер | **Rust** | Единая точка работы с файлами, полная обработка ошибок, анализ ELF через goblin |
| 7 | Лицензия | **GPL-3.0** | Защита open-source, форки остаются открытыми, не ограничивает тестируемые приложения |
| 8 | Rust crate naming | **Префикс `qtiva_`** | Однозначная принадлежность, нет коллизий с crates.io |
| 9 | Логирование C++ | **Qt Logging Categories** | Единая система, Android logcat из коробки, уровни без перекомпиляции |
| 10 | Логирование Rust | **debug-only внутри Rust, ошибки через Result** | Совместимо с flapigen, C++ распаковывает и логирует через Qt |
| 11 | Стиль скриптов | **Синхронный, top-level** | Естественный для QA, простота, без хрупкой интеграции async/Promise с Qt |
| 12 | Работа с файлами | **Вся в Rust** | Единообразие, один язык для парсинга/генерации/валидации |

---

## 3. Диаграмма модулей

```
┌─────────────────────────────────────────────────────────────────────────┐
│                          system-daemon (C++ / Qt 6.8)                  │
│                                                                        │
│  ┌──────────┐  ┌──────────────┐  ┌────────────┐  ┌──────────────────┐ │
│  │  main    │  │ script-runner│  │ recorder-ui│  │ app-manager      │ │
│  │ (entry)  │──│ (QJSEngine)  │  │ (QWidget   │  │ (launch/stop/    │ │
│  │          │  │              │  │  panel)    │  │  monitor apps)   │ │
│  └────┬─────┘  └──────┬───────┘  └────────────┘  └───────┬──────────┘ │
│       │               │                                   │            │
│       │         ┌─────┴─────┐                    ┌────────┴─────────┐  │
│       │         │ ipc-router│                    │ injection-ctrl   │  │
│       │         │ (dispatch │◄──QtRemoteObjects──│ (platform-spec.  │  │
│       │         │  to agent)│   per-app channel  │  LD_PRELOAD/     │  │
│       │         └───────────┘                    │  DYLD/WinInject/ │  │
│       │                                          │  APK repack)     │  │
│  ┌────┴──────────────────────────────────────┐   └──────────────────┘  │
│  │              Rust FFI (flapigen)           │                         │
│  │  ┌──────────────┐ ┌────────────────────┐  │                         │
│  │  │ qtiva_bridge │ │ C++ вызывает Rust  │  │                         │
│  │  │ (staticlib)  │ │ → получает данные  │  │                         │
│  │  └──────┬───────┘ └────────────────────┘  │                         │
│  └─────────┼─────────────────────────────────┘                         │
└────────────┼───────────────────────────────────────────────────────────┘
             │
┌────────────┼───────────────────────────────────────────────────────────┐
│            │              Rust workspace                               │
│  ┌─────────┴──────┐                                                    │
│  │  qtiva_bridge   │──► staticlib, flapigen glue                       │
│  └────┬───┬───┬────┘                                                   │
│       │   │   │                                                        │
│  ┌────┴┐ ┌┴────┐ ┌┴──────────┐ ┌──────────────┐ ┌───────────────────┐ │
│  │confi│ │mapp-│ │  apk      │ │  script      │ │  platform        │ │
│  │g    │ │ing  │ │           │ │              │ │                  │ │
│  │     │ │     │ │  анализ   │ │  генерация   │ │  анализ ELF/     │ │
│  │YAML │ │YAML/│ │  репак    │ │  JS-файлов   │ │  PE/Mach-O,      │ │
│  │parse│ │JSON │ │  patchelf │ │              │ │  Qt-версия,      │ │
│  │valid│ │valid│ │  sign     │ │              │ │  команды запуска  │ │
│  └─────┘ └─────┘ └──────────┘ └──────────────┘ └───────────────────┘ │
│  qtiva_  qtiva_   qtiva_apk    qtiva_script     qtiva_platform       │
│  config  mapping                                                      │
└───────────────────────────────────────────────────────────────────────┘

┌───────────────────────────────────────────────────────────────────────┐
│                 agent (shared library, C++ / Qt AUT version)          │
│                                                                       │
│  ┌────────────┐  ┌────────────────┐  ┌──────────────────────────────┐ │
│  │ hooks      │  │ event-filter   │  │ ro-client                    │ │
│  │ (qthooks   │  │ (Widget/Quick  │  │ (QtRemoteObjects Replica,    │ │
│  │  install)  │──│  event capture │──│  connects to daemon Host)    │ │
│  └────────────┘  │  + action exec)│  └──────────────────────────────┘ │
│                  └────────────────┘                                    │
│  ┌────────────────────────────────────────────────────────────────┐   │
│  │ adb-socket-proxy (Android only)                                │   │
│  │ abstract Unix socket ↔ poll() byte shuttle ↔ QLocalServer     │   │
│  │ Позволяет обойтись без INTERNET permission в APK              │   │
│  └────────────────────────────────────────────────────────────────┘   │
│  Собирается под Qt: 5.15 / 6.2 / 6.5 / 6.8                         │
│  Платформы: Linux (.so), macOS (.dylib), Windows (.dll), Android (.so)│
└───────────────────────────────────────────────────────────────────────┘
```

---

## 4. Описание модулей

### 4.1 System-daemon (C++)

| Модуль | Ответственность |
|--------|----------------|
| **main** | Точка входа. Принимает путь к YAML. Вызывает Rust для валидации. Инициализирует остальные модули. |
| **app-manager** | Управление жизненным циклом тестируемых приложений: запуск с инъекцией, мониторинг состояния, остановка. Поддерживает N одновременных приложений. |
| **injection-ctrl** | Платформо-специфичная инъекция. Абстрактный интерфейс `AbstractInjector` с реализациями: `PreloadInjector` (Linux), `DyldInjector` (macOS), `WindowsInjector` (Windows), `ApkInjector` (Android). |
| **ipc-router** | Управление QtRemoteObjects каналами. Desktop: создаёт Host на уникальном `local:` адресе для каждого приложения. Android: создаёт Host с `addHostSideConnection(QTcpSocket)`, подключаясь как TCP-клиент через ADB tunnel. Включает reconnect-логику. Маршрутизирует команды к нужному агенту. |
| **script-runner** | Выполнение JS-сценариев через QJSEngine. Регистрирует глобальный объект `qtiva` с API. Команды действий (click, verify) отправляет через ipc-router. |
| **recorder-ui** | Минимальная панель записи (QWidget). Кнопки: стоп, сброс, комментарий, режим верификации. Работает внутри daemon, не отдельный процесс. |

### 4.2 Agent (C++, shared library)

| Модуль | Ответственность |
|--------|----------------|
| **hooks** | Установка qthooks (`Q_COREAPP_STARTUP_FUNCTION`). Перехват Startup/AddQObject/RemoveQObject. |
| **agent-init** | Инициализация после запуска event loop (через `Qt::QueuedConnection`). Создание event filter и RO-клиента. |
| **event-filter** | Фильтр событий на `QCoreApplication`. Режим записи: перехватывает действия пользователя, формирует данные для скрипта. Режим воспроизведения: выполняет команды от daemon (click, setText, verify). |
| **ro-client** | QtRemoteObjects Replica. Подключается к daemon Host по адресу из env-переменной. Передаёт события записи → daemon. Принимает команды воспроизведения ← daemon. |
| **adb-socket-proxy** | (Android only) Прокси между abstract Unix domain socket (для ADB forward) и QLocalServer (для QtRemoteObjects). Работает в отдельном QThread с poll()-based byte shuttle. Позволяет обойтись без INTERNET permission в APK — используется AF_UNIX (abstract namespace), не AF_INET. |
| **object-path** | Построение иерархического пути к QObject (через className, objectName, индексы среди siblings). |

### 4.3 Rust workspace

| Crate | Тип | Ответственность |
|-------|-----|----------------|
| **qtiva_bridge** | `staticlib` | flapigen FFI glue. Единственный crate, компилируемый как статическая библиотека и линкуемый с C++. Экспортирует все функции через flapigen. |
| **qtiva_config** | `lib` | Парсинг YAML, валидация конфигурации, подстановка переменных окружения, формирование команд запуска для каждого приложения. |
| **qtiva_mapping** | `lib` | Чтение/запись маппинг-файлов (YAML ↔ JSON). Валидация: уникальность id, формат path. Генерация маппинга из данных записи. |
| **qtiva_apk** | `lib` | Анализ APK (ZIP + ELF через goblin): архитектура, Qt-зависимости. Репак: unzip, copy .so, patchelf, zip, zipalign, apksigner. |
| **qtiva_script** | `lib` | Генерация JS-сценариев из структурированных данных записи. Форматирование, отступы, комментарии. |
| **qtiva_platform** | `lib` | Анализ нативных бинарей (ELF/PE/Mach-O): определение версии Qt, зависимостей, архитектуры. Формирование платформо-специфичных команд запуска. |

---

## 5. IPC-протокол: daemon ↔ agent

### 5.1 Транспорт

Каждое тестируемое приложение получает уникальный QtRemoteObjects канал:

**Desktop (Linux / macOS / Windows):**

| Сторона | Роль | Адрес |
|---------|------|-------|
| Daemon | `QRemoteObjectHost` — слушает | `local:qtiva_app_{id}` |
| Agent | `QRemoteObjectNode` — подключается | `connectToNode("local:qtiva_app_{id}")` |

Адрес передаётся агенту через переменную окружения `QTIVA_RO_ADDRESS`.

**Android:**

На Android использование TCP (`AF_INET`) требует permission `INTERNET` в `AndroidManifest.xml`. Чтобы не модифицировать манифест тестируемого APK, применяется схема с abstract Unix domain socket (`AF_UNIX`), который не требует никаких Android permissions.

| Сторона | Роль | Механизм |
|---------|------|----------|
| Daemon (ПК) | `QRemoteObjectHost` + `addHostSideConnection(tcpSocket)` | Подключается как TCP **клиент** к `localhost:{port}`. ADB туннелирует соединение на устройство. Включает reconnect-логику при разрывах. |
| Agent (устройство) | `AdbSocketProxy` + `QRemoteObjectNode` | `AdbSocketProxy` слушает abstract socket `qtiva_app_{id}` (AF_UNIX). ADB forward пробрасывает TCP-порт ПК в этот abstract socket. Прокси шаттлит байты в QLocalServer. `QRemoteObjectNode` подключается к `local:qtiva_local_{id}`. |

Daemon перед запуском приложения выполняет:
```bash
adb forward tcp:{base_port+i} localabstract:qtiva_app_{id}
```

### 5.2 Совместимость Qt 5.15 ↔ Qt 6.8

QtRemoteObjects использует `QDataStream` для сериализации. Версия потока должна быть зафиксирована на обеих сторонах. В .rep-контракте используем только типы, совместимые между Qt 5 и Qt 6: `QString`, `int`, `bool`, `QVariantMap`, `QList<QString>`. Избегаем типов, чей ABI изменился.

Все данные команд и событий передаются как JSON-строки — это обеспечивает совместимость между версиями Qt и позволяет расширять формат без изменения .rep-контракта.

### 5.3 Контракт (.rep файл)

```
// QtivaAgent.rep — контракт daemon ↔ agent

class QtivaAgent
{
    // === Состояние ===
    PROP(bool applicationRunning = false)
    PROP(QString applicationError = "")

    // === Daemon → Agent: команды воспроизведения ===
    SLOT(void executeAction(const QString &actionJson))
    // actionJson — JSON с командой: {"action":"click","target":"login_btn","params":{}}

    SLOT(void requestVerify(const QString &verifyJson))
    // verifyJson — JSON: {"target":"label","property":"text","expected":"Hello"}

    // === Agent → Daemon: события записи ===
    SIGNAL(actionRecorded(const QString &actionJson))
    // actionJson — JSON: {"action":"buttonClick","target_path":"Main/btn","params":{}}

    SIGNAL(verificationData(const QString &dataJson))
    // dataJson — JSON с данными верификации (свойства выбранного объекта)

    // === Управление ===
    SIGNAL(scriptFinished())
    SIGNAL(applicationPaused(bool isPaused))
    SIGNAL(verificationModeChanged(bool isMode))
}
```

### 5.4 Android: связь через adb forward + AdbSocketProxy

**Ключевое ограничение:** TCP-сокеты на Android требуют permission `INTERNET` в AndroidManifest.xml. При репаке APK мы **не модифицируем манифест** — добавляем только .so файлы. Поэтому связь на стороне устройства идёт через abstract Unix domain socket (AF_UNIX, abstract namespace), который не требует никаких permissions.

**Направление соединения:** Daemon на ПК выступает TCP **клиентом** (не сервером), подключаясь к localhost через ADB forward. На стороне Android agent слушает abstract socket. Это обратное направление относительно desktop-режима, где daemon слушает.

```
daemon (ПК)                                 Android device
┌──────────────────────┐                    ┌──────────────────────────────────┐
│ QRemoteObjectHost    │                    │  agent (внутри APK)              │
│                      │                    │                                  │
│ setHostUrl(          │                    │  AdbSocketProxy:                 │
│  local:qtiva_intern) │                    │   ┌────────────────────────────┐ │
│                      │                    │   │ abstract socket (AF_UNIX)  │ │
│ addHostSide          │   adb forward      │   │ "qtiva_app_{id}"           │ │
│ Connection(          │◄──tcp:{port}───────│   │ listen + accept            │ │
│   tcpSocket)         │  localabstract:    │   │                            │ │
│                      │  qtiva_app_{id}    │   │ poll() byte shuttle        │ │
│ tcpSocket.           │                    │   │ (отдельный QThread)        │ │
│ connectToHost(       │                    │   │         ↕                  │ │
│  127.0.0.1:{port})   │                    │   │ QLocalServer               │ │
│                      │                    │   │ "qtiva_local_{id}"         │ │
│ reconnect on         │                    │   └────────────────────────────┘ │
│ disconnect (2s)      │                    │            ↑                     │
└──────────────────────┘                    │  QRemoteObjectNode               │
                                            │  connectToNode(                  │
                                            │   "local:qtiva_local_{id}")      │
                                            └──────────────────────────────────┘
```

**Поток данных:**

1. Daemon выполняет `adb forward tcp:{port} localabstract:qtiva_app_{id}`
2. Daemon запускает приложение: `adb shell am start ...`
3. Agent инициализируется, `AdbSocketProxy` создаёт:
   - Abstract Unix socket `qtiva_app_{id}` (raw `socket(AF_UNIX)` + `bind` в abstract namespace)
   - `QLocalServer("qtiva_local_{id}")` — внутренний bridge
4. Daemon подключается `QTcpSocket::connectToHost("127.0.0.1", port)` — ADB туннелирует в abstract socket
5. `AdbSocketProxy` принимает ADB-соединение через `accept()`
6. Agent `QRemoteObjectNode::connectToNode("local:qtiva_local_{id}")` — подключается к QLocalServer
7. `AdbSocketProxy` ожидает подключения replica через `QLocalServer::waitForNewConnection()`
8. Byte shuttle: `poll()` на двух fd (adbFd и replicaFd), двунаправленная пересылка

**Reconnect на стороне daemon:**

Daemon обрабатывает разрывы TCP-соединения (отключение устройства, перезапуск приложения) через reconnect с задержкой:

```cpp
QObject::connect(socket, &QTcpSocket::disconnected, [this]() {
    qCWarning(lcIpc) << "ADB tunnel disconnected, reconnecting in 2s...";
    QTimer::singleShot(2000, this, [this]() {
        m_tcpSocket->connectToHost("127.0.0.1", m_port);
    });
});
```

Daemon автоматически выполняет `adb forward` перед запуском приложения.

---

## 6. YAML-схема конфигурации

### 6.1 Полный пример

```yaml
# qtiva.yml — конфигурация проекта тестирования

project: my_app_tests

# Глобальные переменные окружения (подставляются через ${VAR})
env:
  QT_DIR: /opt/qt/6.8.3
  APP_BUILD: /home/user/builds/release
  ANDROID_SDK: ${ANDROID_SDK}  # из системных переменных

# Описание тестируемых приложений
apps:
  # Ключ — идентификатор приложения, используемый в скриптах
  main_app:
    mapping: ./mappings/main_app.yaml
    args: ["--no-splash", "--lang=en"]
    env:
      QT_SCALE_FACTOR: "2"
    profiles:
      linux:
        path: ${APP_BUILD}/linux/my_app
        working_dir: ${APP_BUILD}/linux
      macos:
        path: /Applications/MyApp.app/Contents/MacOS/my_app
      windows:
        path: C:\builds\release\my_app.exe
      android:
        apk: ./apks/my_app-release.apk
        architecture: arm64-v8a
        device: ""  # пусто = первое доступное устройство
        qt_libs: ${QT_DIR}/android_arm64_v8a/lib

  helper_app:
    mapping: ./mappings/helper.yaml
    profiles:
      linux:
        path: ${APP_BUILD}/linux/helper

# Настройки записи тестовых сценариев
record:
  output_dir: ./scripts
  script_template: "test_{timestamp}.js"
  indent_width: 4
  block_comment_min_count: 0
  duplicate_mouse_event: false
  text_index_behavior: only_index  # only_index | only_text | text_index
  generate_cycles: false
  cycle_min_count: 3

# Настройки воспроизведения тестовых сценариев
playback:
  timeout_ms: 5000
  show_elapsed: false
  show_app_log: false
  screenshot_dir: ./screenshots
  scripts:
    - ./scripts/test_login.js
    - ./scripts/test_checkout.js
    - ./scripts/test_cross_app.js
```

### 6.2 Описание полей

| Поле | Тип | Обязательное | Описание |
|------|-----|-------------|----------|
| `project` | string | да | Название проекта |
| `env` | map | нет | Переменные окружения. `${VAR}` подставляются из системных env |
| `apps` | map | да | Тестируемые приложения. Ключ = идентификатор в скриптах |
| `apps.{id}.mapping` | string | да | Путь к маппинг-файлу (YAML) |
| `apps.{id}.args` | list | нет | Аргументы командной строки приложения |
| `apps.{id}.env` | map | нет | Дополнительные env-переменные для приложения |
| `apps.{id}.profiles` | map | да | Платформенные профили (linux/macos/windows/android) |
| `apps.{id}.profiles.{platform}.path` | string | да* | Путь к исполняемому файлу (*для desktop) |
| `apps.{id}.profiles.{platform}.apk` | string | да* | Путь к APK (*для android) |
| `apps.{id}.profiles.{platform}.architecture` | string | нет | Архитектура Android (arm64-v8a, x86_64) |
| `apps.{id}.profiles.{platform}.device` | string | нет | Серийный номер Android-устройства |
| `apps.{id}.profiles.{platform}.qt_libs` | string | нет | Путь к Qt-библиотекам для Android |
| `apps.{id}.profiles.{platform}.working_dir` | string | нет | Рабочая директория |
| `record.*` | — | нет | Настройки записи (все имеют значения по умолчанию) |
| `playback.*` | — | нет | Настройки воспроизведения |
| `playback.scripts` | list | да** | Список скриптов (**обязателен при воспроизведении) |

### 6.3 Валидация (Rust, qtiva_config)

При парсинге Rust выполняет:

1. **Синтаксис YAML** — корректность формата
2. **Обязательные поля** — `project`, `apps`, хотя бы один профиль
3. **Подстановка переменных** — `${VAR}` из `env` секции и системных переменных
4. **Проверка путей** — существование файлов приложений, маппинг-файлов, директорий
5. **Проверка профилей** — наличие профиля для текущей платформы
6. **Проверка приложений** — анализ бинаря: архитектура, Qt-версия, зависимости
7. **Формирование команд запуска** — для каждого приложения формируется готовая строка запуска с учётом платформы, инъекции, переменных окружения

---

## 7. Маппинг-файл

### 7.1 Формат (YAML, редактируется пользователем)

```yaml
# mappings/main_app.yaml
# Маппинг компонентов GUI для приложения main_app

# --- Экран входа ---
- id: login_button
  path: MainWin/QQuickLoader_1/WelcomeScreen/QQuickStackLayout/AviaPage/QQuickColumnLayout/AviaButton
  description: "ВОЙТИ В СИСТЕМУ"

- id: skip_button
  path: MainWin/QQuickLoader_1/WelcomeScreen/QQuickStackLayout/HeaderPage/QQuickRectangle/QQuickRowLayout/QQuickRowLayout_1/AviaButton
  description: "Пропустить"

# --- Главный экран ---
- id: search_field
  path: MainWin/MainScreen/QQuickColumnLayout/SearchBar/QQuickTextInput
  description: "Поле поиска"

- id: settings_btn
  path: MainWin/MainScreen/QQuickRowLayout/SettingsButton
  # description — необязательно
```

### 7.2 Внутренний формат (JSON, передаётся агенту)

```json
[
  {"id": "login_button", "path": "MainWin/QQuickLoader_1/.../AviaButton"},
  {"id": "skip_button", "path": "MainWin/QQuickLoader_1/.../AviaButton"},
  {"id": "search_field", "path": "MainWin/MainScreen/.../QQuickTextInput"},
  {"id": "settings_btn", "path": "MainWin/MainScreen/.../SettingsButton"}
]
```

### 7.3 Валидация (Rust, qtiva_mapping)

1. Корректность YAML
2. Обязательные поля: `id` и `path` у каждой записи
3. Формат `id`: `[a-zA-Z_][a-zA-Z0-9_]*`, не пустой, не более 128 символов
4. Уникальность `id` — дубликаты → ошибка
5. Формат `path`: непустой, корректные сегменты через `/`
6. Предупреждения: одинаковый `path` с разными `id` (возможный дубликат)
7. Предупреждения: `id`, содержащие только автогенерированные имена (подсказка пользователю заменить на осмысленные)

### 7.4 Поток данных

```
Воспроизведение:
  YAML файл → [Rust: parse + validate] → ValidatedMapping (struct) → C++ daemon
  C++ daemon → JSON string через QtRemoteObjects → agent
  agent: QJsonDocument::fromJson() → HashMap<id, path>

Запись:
  agent: перехватывает действия → формирует Vec<{path, description}>
  agent → daemon (через QtRemoteObjects)
  daemon → [Rust: merge с существующим YAML + генерация id] → обновлённый YAML файл
```

---

## 8. JS API скриптов

### 8.1 Глобальный объект `qtiva`

Объект `qtiva` регистрируется в QJSEngine перед выполнением скрипта. Скрипт — top-level код без обёрток.

### 8.2 Управление приложениями

| Функция | Сторона выполнения | Описание |
|---------|-------------------|----------|
| `qtiva.launch(appId)` | daemon | Запускает приложение с инъекцией. Возвращает handle. |
| `qtiva.launch(appId, timeoutSec)` | daemon | С явным таймаутом ожидания запуска. |
| `qtiva.use(appHandle)` | daemon | Переключает контекст на указанное приложение. |
| `qtiva.close(appHandle)` | daemon → agent | Закрывает приложение. |

### 8.3 Действия (отправляются агенту через ipc-router)

| Функция | Описание |
|---------|----------|
| `qtiva.click(id)` | Клик по элементу |
| `qtiva.dblClick(id)` | Двойной клик |
| `qtiva.mouseClick(id, button, x, y)` | Клик с указанием кнопки и координат |
| `qtiva.buttonClick(id)` | Клик по кнопке (QAbstractButton / QML Button) |
| `qtiva.checkButton(id, checked)` | Установка состояния checkbox/toggle |
| `qtiva.setText(id, text)` | Ввод текста |
| `qtiva.setValue(id, value)` | Установка значения (slider, spinbox, calendar) |
| `qtiva.selectItem(id, indexOrText)` | Выбор элемента в combobox/list |
| `qtiva.selectTabItem(id, indexOrText)` | Выбор вкладки |
| `qtiva.expandDelegate(id, indexPath)` | Раскрытие узла дерева |
| `qtiva.collapseDelegate(id, indexPath)` | Свёртывание узла дерева |
| `qtiva.delegateClick(id, row, col)` | Клик по ячейке таблицы |
| `qtiva.delegateDblClick(id, row, col)` | Двойной клик по ячейке |
| `qtiva.triggerAction(id)` | Вызов QAction |
| `qtiva.keyEvent(id, keyText)` | Ввод клавиши |

### 8.4 Ожидания и объекты

| Функция | Описание |
|---------|----------|
| `qtiva.waitFor(id, timeoutSec)` | Ожидание появления объекта |
| `qtiva.waitForCreation(id, timeoutSec)` | Ожидание создания объекта |
| `qtiva.getProperty(id, property)` | Получение значения свойства |

### 8.5 Верификация

| Функция | Описание |
|---------|----------|
| `qtiva.verify(id, property, expected)` | Проверка свойства (с таймаутом по умолчанию) |
| `qtiva.waitForVerify(id, property, expected, timeoutSec)` | Проверка с явным таймаутом |

### 8.6 Утилиты

| Функция | Описание |
|---------|----------|
| `qtiva.sleep(sec)` | Пауза в секундах |
| `qtiva.msleep(msec)` | Пауза в миллисекундах |
| `qtiva.setDefaultTimeout(sec)` | Установка таймаута по умолчанию |
| `qtiva.getEnv(variable)` | Чтение переменной окружения |
| `qtiva.log(message)` | Вывод сообщения в лог |
| `qtiva.screenshot(id, filename)` | Снимок экрана/элемента |

### 8.7 Пример скрипта

```javascript
// test_login_and_search.js
// Тест: вход в систему и поиск рейса

let app = qtiva.launch("main_app");

// Пропускаем экран приветствия
qtiva.click("skip_button");

// Входим в систему
qtiva.click("login_button");
qtiva.setText("username_field", "testuser");
qtiva.setText("password_field", "testpass");
qtiva.click("submit_button");

// Проверяем успешный вход
qtiva.verify("welcome_label", "text", "Добро пожаловать, testuser");

// Ищем рейс
qtiva.setText("search_field", "Москва - Сочи");
qtiva.click("search_button");

// Ожидаем результатов
qtiva.waitFor("results_list", 10);
qtiva.verify("results_count", "text", "Найдено: 5 рейсов");
```

### 8.8 Пример мульти-приложенческого скрипта

```javascript
// test_sender_receiver.js

let sender = qtiva.launch("sender_app");
let receiver = qtiva.launch("receiver_app");

// Отправляем сообщение
qtiva.use(sender);
qtiva.setText("message_input", "Привет из sender!");
qtiva.click("send_button");
qtiva.verify("status_label", "text", "Отправлено");

// Проверяем получение
qtiva.use(receiver);
qtiva.waitFor("notification_popup", 10);
qtiva.verify("received_message", "text", "Привет из sender!");

// Закрываем оба
qtiva.close(sender);
qtiva.close(receiver);
```

---

## 9. Интеграция Rust ↔ C++ (flapigen)

### 9.1 Структура workspace

```
Cargo.toml              # [workspace] members
rust/
  qtiva_bridge/
    Cargo.toml           # staticlib, зависит от всех qtiva_* crates
    build.rs             # flapigen генерация
    src/
      lib.rs             # include generated glue
      glue.rs.in         # flapigen описание интерфейсов
  qtiva_config/
    Cargo.toml
    src/lib.rs
  qtiva_mapping/
    Cargo.toml
    src/lib.rs
  qtiva_apk/
    Cargo.toml
    src/lib.rs
  qtiva_script/
    Cargo.toml
    src/lib.rs
  qtiva_platform/
    Cargo.toml
    src/lib.rs
```

### 9.2 Обработка ошибок: Result через flapigen

flapigen не поддерживает `Result<T, E>` напрямую. Решение — обёртка с явным состоянием:

```rust
// qtiva_bridge/src/error.rs

/// Ошибка, возвращаемая из Rust в C++
pub struct QtivaError {
    code: u32,
    message: String,
    context: String, // например, путь к файлу, где произошла ошибка
}

impl QtivaError {
    pub fn code(&self) -> u32 { self.code }
    pub fn message(&self) -> &str { &self.message }
    pub fn context(&self) -> &str { &self.context }
}

// Коды ошибок
pub const ERR_NONE: u32 = 0;
pub const ERR_YAML_SYNTAX: u32 = 1001;
pub const ERR_YAML_MISSING_FIELD: u32 = 1002;
pub const ERR_PATH_NOT_FOUND: u32 = 1003;
pub const ERR_MAPPING_DUPLICATE_ID: u32 = 2001;
pub const ERR_MAPPING_INVALID_FORMAT: u32 = 2002;
pub const ERR_APK_INVALID: u32 = 3001;
pub const ERR_APK_TOOL_MISSING: u32 = 3002;
pub const ERR_BINARY_ANALYSIS: u32 = 4001;
```

```rust
// Обёртка результата валидации конфигурации
pub struct ConfigResult {
    config: Option<ValidatedConfig>,
    error: Option<QtivaError>,
    warnings: Vec<String>,
}

impl ConfigResult {
    pub fn is_ok(&self) -> bool { self.config.is_some() }
    pub fn has_warnings(&self) -> bool { !self.warnings.is_empty() }
    pub fn config(&self) -> &ValidatedConfig { self.config.as_ref().unwrap() }
    pub fn error(&self) -> &QtivaError { self.error.as_ref().unwrap() }
    pub fn warnings_count(&self) -> usize { self.warnings.len() }
    pub fn warning_at(&self, index: usize) -> &str { &self.warnings[index] }
}
```

### 9.3 flapigen интерфейс (glue.rs.in)

```rust
use qtiva_config::{ValidatedConfig, AppProfile, LaunchCommand};
use qtiva_mapping::{ValidatedMapping, MappingEntry};
use crate::error::{QtivaError, ConfigResult, MappingResult};

// === Ошибки ===
foreign_class!(class QtivaError {
    self_type QtivaError;
    fn QtivaError::code(&self) -> u32;
    fn QtivaError::message(&self) -> &str;
    fn QtivaError::context(&self) -> &str;
});

// === Конфигурация ===
foreign_class!(class ConfigResult {
    self_type ConfigResult;
    fn ConfigResult::is_ok(&self) -> bool;
    fn ConfigResult::has_warnings(&self) -> bool;
    fn ConfigResult::config(&self) -> &ValidatedConfig;
    fn ConfigResult::error(&self) -> &QtivaError;
    fn ConfigResult::warnings_count(&self) -> usize;
    fn ConfigResult::warning_at(&self, index: usize) -> &str;
});

foreign_class!(class ValidatedConfig {
    self_type ValidatedConfig;
    fn ValidatedConfig::project_name(&self) -> &str;
    fn ValidatedConfig::app_count(&self) -> usize;
    fn ValidatedConfig::app_id_at(&self, index: usize) -> &str;
    fn ValidatedConfig::launch_command_for(&self, app_id: &str) -> &str;
    fn ValidatedConfig::mapping_path_for(&self, app_id: &str) -> &str;
    fn ValidatedConfig::record_indent_width(&self) -> u32;
    fn ValidatedConfig::record_output_dir(&self) -> &str;
    fn ValidatedConfig::playback_timeout_ms(&self) -> u32;
    fn ValidatedConfig::playback_script_count(&self) -> usize;
    fn ValidatedConfig::playback_script_at(&self, index: usize) -> &str;
});

// === Маппинг ===
foreign_class!(class MappingResult {
    self_type MappingResult;
    fn MappingResult::is_ok(&self) -> bool;
    fn MappingResult::json_data(&self) -> &str;  // JSON строка для передачи агенту
    fn MappingResult::error(&self) -> &QtivaError;
    fn MappingResult::warnings_count(&self) -> usize;
    fn MappingResult::warning_at(&self, index: usize) -> &str;
});

// === Генерация файлов (запись) ===
foreign_class!(class ScriptGenInput {
    self_type ScriptGenInput;
    constructor ScriptGenInput::new() -> ScriptGenInput;
    fn ScriptGenInput::add_action(&mut self, action_json: &str);
    fn ScriptGenInput::set_indent_width(&mut self, width: u32);
});

foreign_class!(class FileWriteResult {
    self_type FileWriteResult;
    fn FileWriteResult::is_ok(&self) -> bool;
    fn FileWriteResult::error(&self) -> &QtivaError;
});

// === Главный сервис ===
foreign_class!(class QtivaRustService {
    self_type QtivaRustService;
    constructor QtivaRustService::new() -> QtivaRustService;

    // Конфигурация
    fn QtivaRustService::validate_config(&self, yaml_path: &str) -> ConfigResult;

    // Маппинг
    fn QtivaRustService::validate_mapping(&self, yaml_path: &str) -> MappingResult;

    // Генерация файлов после записи
    fn QtivaRustService::write_script(
        &self, input: &ScriptGenInput, output_path: &str
    ) -> FileWriteResult;
    fn QtivaRustService::write_mapping(
        &self, entries_json: &str, output_path: &str
    ) -> FileWriteResult;

    // Анализ бинарей
    fn QtivaRustService::analyze_binary(&self, path: &str) -> &str;  // JSON

    // APK
    fn QtivaRustService::analyze_apk(&self, apk_path: &str) -> &str;  // JSON
    fn QtivaRustService::repack_apk(&self, config_json: &str) -> FileWriteResult;
});
```

### 9.4 Пример int main (C++)

```cpp
// src/main.cpp
#include <QCoreApplication>
#include <QLoggingCategory>

#include "cpp/QtivaRustService.hpp"
#include "cpp/ConfigResult.hpp"
#include "cpp/QtivaError.hpp"
#include "cpp/ValidatedConfig.hpp"

Q_LOGGING_CATEGORY(lcMain, "qtiva.main")

static void printUsage(const char* app) {
    qCInfo(lcMain) << "Usage:" << app << "<config.yml> [--record | --play]";
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    const auto configPath = QString::fromLocal8Bit(argv[1]);

    // Инициализация Rust-сервиса
    qtiva_bridge::QtivaRustService rust;

    // Валидация конфигурации
    qCInfo(lcMain) << "Validating config:" << configPath;
    auto result = rust.validate_config(configPath.toStdString().c_str());

    if (!result.is_ok()) {
        auto err = result.error();
        qCCritical(lcMain) << "Config error [" << err.code() << "]:"
                           << err.message().data();
        if (strlen(err.context().data()) > 0) {
            qCCritical(lcMain) << "  Context:" << err.context().data();
        }
        return 1;
    }

    // Вывод предупреждений
    for (size_t i = 0; i < result.warnings_count(); ++i) {
        qCWarning(lcMain) << "Config warning:" << result.warning_at(i).data();
    }

    // Получение валидированной конфигурации
    auto config = result.config();
    qCInfo(lcMain) << "Project:" << config.project_name().data();
    qCInfo(lcMain) << "Apps:" << config.app_count();

    for (size_t i = 0; i < config.app_count(); ++i) {
        auto appId = config.app_id_at(i);
        auto cmd = config.launch_command_for(appId.data());
        qCInfo(lcMain) << "  App" << appId.data() << "->" << cmd.data();
    }

    // Валидация маппинг-файлов
    for (size_t i = 0; i < config.app_count(); ++i) {
        auto appId = config.app_id_at(i);
        auto mappingPath = config.mapping_path_for(appId.data());
        qCInfo(lcMain) << "Validating mapping for" << appId.data();

        auto mapResult = rust.validate_mapping(mappingPath.data());
        if (!mapResult.is_ok()) {
            auto err = mapResult.error();
            qCCritical(lcMain) << "Mapping error:" << err.message().data();
            return 1;
        }
        qCInfo(lcMain) << "  Mapping OK, JSON size:"
                       << strlen(mapResult.json_data().data()) << "bytes";
    }

    qCInfo(lcMain) << "All validations passed. Ready to launch.";

    // Далее: запуск app-manager, script-runner, и т.д.
    // return app.exec();
    return 0;
}
```

### 9.5 CMakeLists.txt (корневой)

```cmake
cmake_minimum_required(VERSION 3.16)
project(qtiva LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Qt ---
find_package(Qt6 REQUIRED COMPONENTS Core Qml RemoteObjects Widgets)

# --- Rust ---
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(rust_cargo)

set(FLAPIGEN_RESULT_DIR "${PROJECT_BINARY_DIR}")

set(flapigen_DEPS
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/qtiva_bridge/src/glue.rs.in"
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/qtiva_bridge/build.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/qtiva_bridge/Cargo.toml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
)

build_library_with_cargo_and_flapigen(
    RUST_BUILD_CWD "${CMAKE_CURRENT_SOURCE_DIR}/rust/qtiva_bridge"
    LIB_NAME qtiva_rust
    HEADERS_OUT_DIR "${FLAPIGEN_RESULT_DIR}"
    FLAPIGEN_SRCS ${flapigen_DEPS}
)

# --- Daemon ---
add_executable(qtiva
    src/main.cpp
)

target_link_libraries(qtiva PRIVATE
    Qt6::Core
    Qt6::Qml
    Qt6::RemoteObjects
    Qt6::Widgets
    qtiva_rust
)
```

---

## 10. Кроссплатформенная инъекция

### 10.1 Абстрактный интерфейс

```cpp
// src/injection/abstract_injector.hpp
namespace qtiva::injection {

class AbstractInjector : public QObject {
    Q_OBJECT
public:
    virtual ~AbstractInjector() = default;

    virtual bool launch(const QString& appPath,
                        const QStringList& args,
                        const QString& agentLibPath,
                        const QString& roAddress,
                        const QProcessEnvironment& env) = 0;

    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    virtual int exitCode() const = 0;
    virtual QString errorMessage() const = 0;

signals:
    void started();
    void finished(int exitCode);
    void errorOccurred(const QString& message);
    void stdoutMessage(const QString& message);
};

// Фабрика
std::unique_ptr<AbstractInjector> createInjector(Platform platform);

} // namespace qtiva::injection
```

### 10.2 Реализации

| Платформа | Класс | Механизм |
|-----------|-------|----------|
| Linux | `PreloadInjector` | `QProcess` с `LD_PRELOAD=agent.so` в env |
| macOS | `DyldInjector` | `QProcess` с `DYLD_INSERT_LIBRARIES=agent.dylib` в env |
| Windows | `WindowsInjector` | `CreateProcess(SUSPENDED)` → `VirtualAllocEx` → `WriteProcessMemory` → `CreateRemoteThread(LoadLibraryW)` → `ResumeThread`. Логика встроена в daemon. |
| Android | `ApkInjector` | Rust репак APK (добавление .so агента + зависимостей, patchelf, zipalign, apksigner) → `adb install` → `adb forward` → `adb shell am start`. **AndroidManifest.xml не модифицируется** — INTERNET permission не добавляется. Связь через abstract Unix domain socket (AF_UNIX), не требующий permissions. |

### 10.3 Переменные окружения для агента

Daemon устанавливает перед запуском:

| Переменная | Описание | Платформа |
|-----------|----------|-----------|
| `QTIVA_RO_ADDRESS` | Адрес QtRemoteObjects. Desktop: `local:qtiva_app_{id}`. Android: не используется (адрес формируется AdbSocketProxy). | Desktop |
| `QTIVA_LAUNCH_MODE` | `record` или `play` | Все |
| `QTIVA_APP_ID` | Идентификатор приложения из конфигурации | Все |
| `QTIVA_ADB_ABSTRACT_NAME` | Имя abstract socket для ADB proxy (`qtiva_app_{id}`) | Android |
| `QTIVA_ADB_LOCAL_NAME` | Имя QLocalServer для внутреннего bridge (`qtiva_local_{id}`) | Android |

---

## 11. Поддержка нескольких версий Qt

### 11.1 Стратегия

Agent собирается отдельно под каждую версию Qt. Одна кодовая база с `#ifdef` / `QT_VERSION_CHECK`:

```cpp
// agent/compat.hpp
#include <QtGlobal>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    #define QTIVA_QT6
#else
    #define QTIVA_QT5
#endif

// Пример: mousePosition() vs pos()
inline QPointF eventPosition(const QMouseEvent* event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position();
#else
    return event->localPos();
#endif
}

// Пример: QList изменился в Qt6 (внутренняя реализация),
// но API совместим для наших целей
```

### 11.2 Сборка агента

CMake определяет версию Qt при конфигурации:

```cmake
# agent/CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(qtiva_agent LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Ищем Qt — подхватит ту версию, которая в CMAKE_PREFIX_PATH
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Quick RemoteObjects)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Quick RemoteObjects)

message(STATUS "Building agent for Qt ${QT_VERSION}")

add_library(qtiva_agent SHARED
    agent.cpp
    agent_initializer.cpp
    hooks.cpp
    event_filter.cpp
    object_path.cpp
    ro_client.cpp
)

target_link_libraries(qtiva_agent PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::RemoteObjects
)

# Имя библиотеки включает версию Qt для различения
set_target_properties(qtiva_agent PROPERTIES
    OUTPUT_NAME "qtiva_agent_qt${QT_VERSION_MAJOR}${QT_VERSION_MINOR}"
)
```

### 11.3 Выбор агента в runtime

Rust-часть (`qtiva_platform`) анализирует бинарь тестируемого приложения, определяет версию Qt (по зависимостям: `libQt5Core.so.5` vs `libQt6Core.so.6` на Linux; `Qt5Core.dll` vs `Qt6Core.dll` на Windows; `@rpath/QtCore.framework` с проверкой версии на macOS; `libQt5Core_arm64-v8a.so` vs `libQt6Core_arm64-v8a.so` в APK). На основании этого daemon выбирает соответствующую библиотеку агента:

```
lib/
  qtiva_agent_qt515.so    # для Qt 5.15 приложений
  qtiva_agent_qt62.so     # для Qt 6.2 приложений
  qtiva_agent_qt65.so     # для Qt 6.5 приложений
  qtiva_agent_qt68.so     # для Qt 6.8 приложений
```

Rust возвращает daemon-у не только версию Qt, но и полный путь к подходящему агенту.

### 11.4 Ключевые различия Qt 5 vs Qt 6 в агенте

| Аспект | Qt 5.15 | Qt 6.x |
|--------|---------|--------|
| `QMouseEvent::pos()` | `localPos()` | `position()` |
| `QWheelEvent::delta()` | `angleDelta()` | `angleDelta()` (одинаково) |
| `QList<T>` ABI | COW, отдельная реализация | Совпадает с `QVector` |
| `QRegExp` | Доступен | Удалён, только `QRegularExpression` |
| `qthooks_p.h` | Стабилен | Стабилен (API одинаковый) |
| `QRemoteObjectNode` | `connectToNode(QUrl)` | `connectToNode(QUrl)` (API совместим) |

---

## 12. Пошаговый план реализации

### Фаза 0: Фундамент (MVP-0)

**Цель:** Работающий скелет: `int main` → Rust YAML парсинг → валидация → вывод результата.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 0.1 | Скелет проекта: CMakeLists.txt, Cargo.toml workspace, cmake/rust_cargo.cmake, пустые crates | Проект конфигурируется и собирается (пустой бинарь) на Linux |
| 0.2 | `qtiva_config`: парсинг YAML (serde_yaml), подстановка `${VAR}`, структура `ValidatedConfig` | Rust unit-тесты: парсинг эталонного YAML, подстановка переменных, ошибки при невалидном YAML |
| 0.3 | `qtiva_bridge`: flapigen glue для `QtivaRustService.validate_config()`, `ConfigResult`, `QtivaError` | C++ `main` вызывает Rust, получает `ConfigResult`, логирует через `qCInfo` |
| 0.4 | `qtiva_mapping`: парсинг YAML маппинга, валидация, конвертация в JSON | Rust unit-тесты: валидация, дубликаты id, конвертация в JSON |
| 0.5 | Интеграция маппинга в bridge: `validate_mapping()` → `MappingResult` с JSON | `main` валидирует и конфиг, и маппинг. Полный цикл на Linux |
| 0.6 | Сборка и тест на macOS и Windows | CI-проверка: тот же `main` собирается и работает на всех трёх ОС |

### Фаза 1: Анализ бинарей и платформы

**Цель:** Rust анализирует тестируемые приложения, определяет Qt-версию, формирует команды запуска.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 1.1 | `qtiva_platform`: анализ ELF (goblin) — определение Qt-версии, зависимостей | Unit-тесты с реальными .so файлами разных версий Qt |
| 1.2 | `qtiva_platform`: анализ PE (Windows .exe/.dll) и Mach-O (macOS) | Тесты на реальных бинарях |
| 1.3 | `qtiva_platform`: формирование команд запуска для каждой платформы (с LD_PRELOAD/DYLD/etc.) | Unit-тесты: для данного бинаря + платформы генерируется правильная команда |
| 1.4 | Интеграция в `qtiva_config`: валидация теперь включает анализ бинарей | `validate_config()` проверяет не только пути, но и совместимость Qt-версий |

### Фаза 2: APK-анализ и репак

**Цель:** Полный цикл работы с Android APK.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 2.1 | `qtiva_apk`: распаковка APK (zip crate), анализ .so зависимостей через goblin | Unit-тесты: из APK извлекается список .so, их зависимости, архитектура |
| 2.2 | `qtiva_apk`: определение Qt-версии и недостающих зависимостей для агента | Тест: для данного APK формируется список библиотек, которые нужно добавить |
| 2.3 | `qtiva_apk`: репак — copy .so, вызов patchelf, zip, zipalign, apksigner | Integration-тест: репакованный APK устанавливается на эмулятор |
| 2.4 | Проверка окружения: наличие patchelf/zipalign/apksigner/adb с диагностикой | Тест: при отсутствии утилиты — понятная ошибка |

### Фаза 3: Инъекция и IPC

**Цель:** Daemon запускает приложение с инъекцией, устанавливает RO-канал.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 3.1 | Минимальный agent: hooks + agent-init + ro-client (только подключение) | Agent загружается в тестовое приложение, подключается к daemon через RO |
| 3.2 | `PreloadInjector` (Linux): daemon запускает приложение с LD_PRELOAD | Тестовое приложение запускается с агентом, RO-канал установлен |
| 3.3 | `DyldInjector` (macOS) | То же на macOS |
| 3.4 | `WindowsInjector` (Windows): встроенный в daemon | То же на Windows |
| 3.5 | `ApkInjector` (Android): репак + adb install + adb forward + am start | Агент в переупакованном APK подключается к daemon через adb forward |
| 3.6 | .rep контракт: `executeAction`, `actionRecorded`, прокидывание JSON | Daemon отправляет команду агенту, агент получает и логирует |

### Фаза 4: Воспроизведение сценариев

**Цель:** Daemon выполняет JS-скрипт, команды исполняются в тестируемом приложении.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 4.1 | `script-runner`: QJSEngine, регистрация объекта `qtiva`, `launch()`, `use()` | JS-скрипт запускает приложение через daemon |
| 4.2 | Agent: `event-filter` — выполнение `click`, `setText` из JSON-команды | Скрипт `qtiva.click("btn")` кликает по кнопке в тестовом приложении |
| 4.3 | Agent: `verify` — проверка свойств | `qtiva.verify("label", "text", "Hello")` работает |
| 4.4 | Agent: `waitFor`, `waitForCreation`, таймауты | Ожидания работают корректно с таймаутами |
| 4.5 | Мульти-приложение: `launch` двух приложений, `use()`, переключение контекста | Скрипт из раздела 8.8 выполняется успешно |
| 4.6 | WidgetEventFilter: поддержка всех виджетов из QtAda (порт) | Все действия из data/verify_reference_for_qt_widgets.js воспроизводятся |
| 4.7 | QuickEventFilter: поддержка QML-компонентов (порт) | Аналогично для QtQuick |

### Фаза 5: Запись сценариев

**Цель:** Agent записывает действия пользователя, daemon формирует скрипт и маппинг.

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 5.1 | Agent: WidgetEventFilter в режиме записи — перехват событий, формирование JSON | Действия пользователя транслируются в JSON и отправляются daemon |
| 5.2 | Agent: QuickEventFilter в режиме записи | То же для QtQuick |
| 5.3 | `qtiva_script`: генерация JS из списка действий | Rust формирует .js файл из структурированных данных |
| 5.4 | `qtiva_mapping`: merge новых записей с существующим маппинг-файлом | Новые компоненты добавляются, существующие id сохраняются |
| 5.5 | `recorder-ui`: панель записи (стоп, сброс, комментарий, верификация) | Панель отображается, управляет процессом записи |
| 5.6 | Полный цикл: запись → генерация скрипта → воспроизведение записанного | Записанный скрипт воспроизводится без ошибок |

### Фаза 6: Стабилизация и расширение

| Итерация | Артефакт | Критерий приёма |
|----------|----------|-----------------|
| 6.1 | Сборка агента под все Qt-версии (5.15, 6.2, 6.5, 6.8) | CI собирает 4 варианта агента |
| 6.2 | Кроссплатформенный integration-тест: Linux + macOS + Windows | CI: один и тот же скрипт выполняется на 3 ОС |
| 6.3 | Android integration-тест на эмуляторе | CI или ручной тест: запись + воспроизведение на эмуляторе |
| 6.4 | Python-скрипты (CPython embedded) — v2 | Базовая поддержка Python-сценариев |

---

## 13. CI (GitHub Actions)

### 13.1 Минимальный workflow (фаза 0)

```yaml
# .github/workflows/ci.yml
name: CI

on:
  push:
    branches: [main, develop]
  pull_request:
    branches: [main]

env:
  CARGO_TERM_COLOR: always
  QT_VERSION: "6.8.3"

jobs:
  # === Rust unit-тесты (без Qt) ===
  rust-tests:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: dtolnay/rust-toolchain@stable
      - name: Run Rust tests
        run: cargo test --workspace

  # === Полная сборка: Linux ===
  build-linux:
    runs-on: ubuntu-latest
    needs: rust-tests
    steps:
      - uses: actions/checkout@v4
      - uses: dtolnay/rust-toolchain@stable
      - name: Install Qt
        uses: jurplel/install-qt-action@v4
        with:
          version: ${{ env.QT_VERSION }}
          modules: "qtremoteobjects"
      - name: Configure
        run: cmake -B build -DCMAKE_BUILD_TYPE=Release
      - name: Build
        run: cmake --build build --parallel
      - name: Test
        run: |
          cd build
          ./qtiva ../tests/fixtures/valid_config.yml

  # === Полная сборка: macOS ===
  build-macos:
    runs-on: macos-latest
    needs: rust-tests
    steps:
      - uses: actions/checkout@v4
      - uses: dtolnay/rust-toolchain@stable
      - name: Install Qt
        uses: jurplel/install-qt-action@v4
        with:
          version: ${{ env.QT_VERSION }}
          modules: "qtremoteobjects"
      - name: Configure
        run: cmake -B build -DCMAKE_BUILD_TYPE=Release
      - name: Build
        run: cmake --build build --parallel
      - name: Test
        run: ./build/qtiva tests/fixtures/valid_config.yml

  # === Полная сборка: Windows ===
  build-windows:
    runs-on: windows-latest
    needs: rust-tests
    steps:
      - uses: actions/checkout@v4
      - uses: dtolnay/rust-toolchain@stable
      - name: Install Qt
        uses: jurplel/install-qt-action@v4
        with:
          version: ${{ env.QT_VERSION }}
          modules: "qtremoteobjects"
      - name: Configure
        run: cmake -B build -DCMAKE_BUILD_TYPE=Release
      - name: Build
        run: cmake --build build --parallel
      - name: Test
        run: .\build\Release\qtiva.exe tests\fixtures\valid_config.yml

  # === Rust clippy + format ===
  rust-quality:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: dtolnay/rust-toolchain@stable
        with:
          components: clippy, rustfmt
      - name: Format check
        run: cargo fmt --all -- --check
      - name: Clippy
        run: cargo clippy --workspace -- -D warnings
```

### 13.2 Расширение CI (фазы 2+)

По мере роста проекта добавляются:

- **Agent build matrix:** сборка агента под Qt 5.15 / 6.2 / 6.5 / 6.8 (через матрицу `strategy.matrix.qt_version`)
- **Android build:** сборка агента через NDK toolchain + тест на эмуляторе (в Docker)
- **Integration tests:** запуск тестового Qt-приложения с агентом, выполнение скрипта, проверка результата
- **Docker:** контейнеры для воспроизводимых сборок и тестов на разных дистрибутивах Linux

---

## 14. Безопасность и best practices

### 14.1 Управление зависимостями

- **Rust:** `Cargo.lock` коммитится в репозиторий. Регулярный `cargo audit` для проверки уязвимостей.
- **C++/Qt:** Зависимость только от Qt 6.8 LTS. Никаких сторонних C++ библиотек сверх Qt.
- **Минимальные зависимости агента:** Agent зависит только от Qt-модулей (Core, Widgets, Quick, RemoteObjects). Никаких Rust/сторонних библиотек — агент инъектируется в чужой процесс.

### 14.2 Разделение модулей

- Daemon и agent — **разные CMake-таргеты**, разные директории, разные зависимости.
- Rust crates разделены по функциональности. Только `qtiva_bridge` знает о flapigen.
- Общий код (константы, переменные окружения) — в отдельном заголовке `common/constants.hpp`, который используют и daemon, и agent.

### 14.3 Версионирование API

- .rep-контракт (`QtivaAgent.rep`) версионируется. Все данные — JSON-строки, что позволяет расширять формат без ломающих изменений.
- flapigen-интерфейс: новые функции добавляются без удаления старых.
- YAML-конфигурация: новые поля всегда опциональны с значениями по умолчанию.

### 14.4 Обработка ошибок

- **Rust → C++:** Все Rust-функции возвращают Result-обёртки (`ConfigResult`, `MappingResult`, `FileWriteResult`). C++ проверяет `is_ok()` и логирует через Qt Logging Categories.
- **Rust внутри:** `debug!()` / `dbg!()` только для debug-сборок. Panic-и не допускаются в публичных функциях — все ошибки обрабатываются через `Result`.
- **Agent:** Ошибки агента не должны крашить тестируемое приложение. Все действия обёрнуты в try/catch на уровне event filter.

### 14.5 Логирование

```
# Управление уровнями без перекомпиляции:
QT_LOGGING_RULES="qtiva.main.debug=true;qtiva.agent.debug=false;qtiva.injection.debug=true"
```

Категории:

| Категория | Использование |
|-----------|--------------|
| `qtiva.main` | Точка входа, общее управление |
| `qtiva.config` | Парсинг/валидация конфигурации |
| `qtiva.injection` | Процесс инъекции |
| `qtiva.ipc` | QtRemoteObjects коммуникация |
| `qtiva.script` | Выполнение JS-сценариев |
| `qtiva.recorder` | Панель записи |
| `qtiva.agent` | Внутри агента |
| `qtiva.agent.events` | Перехваченные события (verbose) |

### 14.6 Лицензирование

- Проект: GPL-3.0-or-later
- Файл `LICENSE` в корне репозитория
- Заголовок в каждом файле исходного кода:

```
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 <Автор>
```

---

## 15. Открытые вопросы и риски

### 15.1 Риски

| # | Риск | Вероятность | Влияние | Митигация |
|---|------|-------------|---------|-----------|
| R1 | QtRemoteObjects несовместимость Qt 5.15 ↔ 6.8 на уровне сериализации | Средняя | Высокое | Ранний PoC (фаза 3): проверить сериализацию между версиями. Fallback: фиксация QDataStream::Qt_5_15 на обеих сторонах. Крайний вариант: свой транспорт на TCP + JSON (без QtRemoteObjects) |
| R2 | flapigen не поддерживает нужную сигнатуру (например, Vec<Struct>) | Низкая | Среднее | Обход: возвращать JSON-строку вместо сложных структур. Уже проверено в тестовом проекте |
| R3 | macOS SIP блокирует DYLD_INSERT_LIBRARIES для подписанных приложений | Низкая (тестировали) | Высокое | Тестирование с debug-сборками. Документация: «для release-сборок нужно `codesign --remove-signature`» |
| R4 | patchelf ломает ELF при неожиданной структуре APK | Средняя | Среднее | Валидация ELF до и после patchelf. Резервное копирование перед модификацией |
| R5 | QJSEngine ограничения в Qt 6.8 (ES-совместимость) | Низкая | Среднее | API скриптов простой (нет async/import). PoC в фазе 4.1 |

### 15.2 Открытые вопросы

| # | Вопрос | Когда решать |
|---|--------|-------------|
| Q1 | Точный формат QDataStream версии для кросс-Qt RO-совместимости | Фаза 3 (PoC) |
| Q2 | Нужен ли fallback-транспорт (plain TCP + JSON) если RO несовместим? | Фаза 3 |
| Q3 | Стратегия обновления агента при обновлении тестируемого приложения (другая Qt-версия) | Фаза 6 |
| Q4 | Подход к тестированию QML-only приложений (без QWidget) — отличия в event filter | Фаза 4.7 |
| Q5 | Поддержка нескольких Android-устройств одновременно | v2+ |
| Q6 | Python-скрипты: CPython embedding vs subprocess | v2+ |

---

## 16. Первые шаги

Конкретные действия для начала реализации итерации 0.1.

### 16.1 Toolchains

Установить на рабочую машину (Manjaro Linux):

```bash
# Rust stable + cargo
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
rustup default stable

# Qt 6.8.3 (через aqtinstall или системный пакетный менеджер)
pip install aqtinstall
aqt install-qt linux desktop 6.8.3 -m qtremoteobjects
# Или: через Online Installer от Qt

# CMake 3.16+
sudo pacman -S cmake ninja

# Проверка
rustc --version    # >= 1.75
cargo --version
cmake --version    # >= 3.16
qmake6 --version   # Qt 6.8.x
```

### 16.2 Структура репозитория (начальная)

```
qtiva/
├── CMakeLists.txt
├── Cargo.toml                  # [workspace]
├── LICENSE                     # GPL-3.0
├── README.md
├── rust-toolchain.toml         # channel = "stable"
├── cmake/
│   └── rust_cargo.cmake        # из тестового проекта (адаптированный)
├── src/
│   └── main.cpp                # из раздела 9.4
├── rust/
│   ├── qtiva_bridge/
│   │   ├── Cargo.toml
│   │   ├── build.rs
│   │   └── src/
│   │       ├── lib.rs
│   │       ├── glue.rs.in
│   │       └── error.rs
│   ├── qtiva_config/
│   │   ├── Cargo.toml
│   │   └── src/
│   │       └── lib.rs
│   └── qtiva_mapping/
│       ├── Cargo.toml
│       └── src/
│           └── lib.rs
├── agent/                      # пока пустая, для фазы 3
│   └── CMakeLists.txt
├── tests/
│   └── fixtures/
│       ├── valid_config.yml    # эталонный YAML
│       ├── invalid_config.yml  # для тестов ошибок
│       └── mappings/
│           └── test_app.yaml   # эталонный маппинг
└── .github/
    └── workflows/
        └── ci.yml              # из раздела 13.1
```

### 16.3 Минимальные команды сборки

```bash
# Клонируем / создаём репозиторий
mkdir qtiva && cd qtiva
git init

# Создаём структуру (файлы из этого документа)
# ...

# Первая сборка
cmake -B build -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/path/to/qt/6.8.3/gcc_64
cmake --build build --parallel

# Запуск
./build/qtiva tests/fixtures/valid_config.yml

# Rust тесты (отдельно)
cargo test --workspace
```

### 16.4 Что подготовить до первой итерации

1. **Установить toolchains** (пункт 16.1)
2. **Создать репозиторий** на GitHub с `.gitignore` для CMake + Rust + Qt
3. **Подготовить эталонный YAML** (`tests/fixtures/valid_config.yml`) — на основе примера из раздела 6.1, с реальными путями к вашим тестовым приложениям
4. **Подготовить эталонный маппинг** (`tests/fixtures/mappings/test_app.yaml`) — взять из существующих JSON-маппингов QtAda и конвертировать в YAML-формат
5. **Скопировать `cmake/rust_cargo.cmake`** из тестового проекта cpp_rust_bridge
6. **Скопировать `rust-toolchain.toml`** из тестового проекта

После подготовки этих артефактов можно начинать реализацию итерации 0.1.

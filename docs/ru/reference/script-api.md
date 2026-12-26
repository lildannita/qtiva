# Команды сценариев

Сценарий - это обычный файл JavaScript. Команды доступны как глобальные функции, импортировать их не нужно. `import`, `require`, `console`, `setTimeout` и другие функции браузера и Node.js недоступны.

Используется ES2016 (ECMAScript 7). Более новые возможности могут не работать.

В описаниях `[...]` обозначает необязательный аргумент. Пропустить аргумент в середине нельзя, если об этом не сказано отдельно.

## Содержание

- [Общие правила](#общие-правила)
- [Приложения](#приложения) (`launch`, `use`, `close`, `waitForClose`, `appState`, `appPlatform`, `appLocale`, `appTranslate`)
- [Ожидание и поиск](#ожидание-и-поиск) (`waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`)
- [Кнопки](#кнопки) (`buttonClick`, `buttonDblClick`, `buttonPress`, `buttonHold`, `checkButton`)
- [Мышь](#мышь) (`mouseClick`, `mouseDblClick`, `mouseHold`, `wheelEvent`, `mouseAreaClick`, `mouseAreaDblClick`, `mouseAreaPress`, `mouseAreaHold`, `clickOutside`)
- [Касания](#касания) (`touchClick`, `touchDblClick`, `touchHold`)
- [Текст и клавиши](#текст-и-клавиши) (`setText`, `typeText`, `keyEvent`)
- [Значения](#значения) (`setValue`, `changeValue`)
- [Выбор элементов](#выбор-элементов) (`selectItem`, `selectTabItem`, `selectViewItem`)
- [Списки, таблицы и деревья](#списки-таблицы-и-деревья) (`delegateClick`, `delegateDblClick`, `expandDelegate`, `collapseDelegate`, `setSelection`, `clearSelection`, `undoCommand`)
- [Меню, диалоги, окна](#меню-диалоги-окна) (`triggerAction`, `closeDialog`, `closeWindow`)
- [Свойства и проверки](#свойства-и-проверки) (`getProperty`, `verify`, `assert`)
- [Окружение и время](#окружение-и-время) (`getEnv`, `setEnv`, `unsetEnv`, `getAppEnv`, `sleep`, `setDefaultTimeout`)
- [Константы](#константы)

## Общие правила

**Объект** (`target`) задаётся идентификатором из [маппинг-файла](mapping.md) текущего приложения или ссылкой, которую вернули `waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`. Идентификатор ищется в приложении, выбранном через `use()`. Ссылка сохраняет привязку к своему приложению и работает после вызова `use()` для другого приложения.

**Ожидание.** Перед действием команда ждёт, пока объект появится, станет видимым и доступным (`visible` и `enabled`). Если действию нужна определённая строка, ячейка или состояние, команда ждёт и этого.

Время ожидания задаёт `timeout` в [конфиге](config.md#воспроизведение-playback) (по умолчанию 5 секунд) или `setDefaultTimeout()`. На само действие после ожидания даётся ещё столько же времени.

Командам `getProperty`, `verify`, `waitForCreation`, `findDelegate`, `findDelegates`, `closeDialog` и `closeWindow` достаточно, чтобы объект существовал. Для действий (`QAction`, `Action`), а также для `ListView` и `GridView` проверяется только `enabled`. Команда [`triggerAction`](#triggeractionaction-checked) ждёт ещё, пока `QAction` станет видимым.

**Время.** Время ожидания задаётся в секундах. Допускаются дробные значения не меньше 0.001. Длительность нажатия в командах `...Hold` задаётся в миллисекундах.

**Координаты** `x` и `y` задаются в пикселях. Дробная часть отбрасывается.

**Прокрутка.** Если объект внутри области прокрутки не виден, команды мыши, касаний и клавиатуры, а также `changeValue` сначала прокручивают область к нему.

**Ошибки.** Неудачная команда выбрасывает исключение. Если его не перехватить через `try/catch`, сценарий останавливается и считается упавшим. Неверные аргументы тоже вызывают ошибку, чаще всего `Incorrect API usage`.

**Модификаторы** задаются строкой с названиями через `+`, например `"Ctrl"` или `"Ctrl+Shift"`. Доступны `Meta`, `Ctrl`, `Alt`, `Shift`. Регистр не важен. Модификаторы передаются последним аргументом, а остальные необязательные аргументы перед ними можно опустить. На macOS `Ctrl` соответствует клавише Command, а `Meta` соответствует Control, как принято в Qt.

**Конец сценария.** Оставшиеся приложения закрываются автоматически с обычным временем ожидания, как в `close()`. Если приложение не закрылось вовремя или упало, а сценарий этого не заметил, сценарий считается упавшим.

## Приложения

Если одно приложение падает, qtiva закрывает остальные. Запустить новые приложения в этом сценарии нельзя. К приложению, которое не закрылось вовремя в `close()`, это не относится.

Команда-действие может закрыть приложение, например нажать кнопку «Выход». Если приложение при этом завершилось нормально, команда считается успешной. Команды, которые ждут или читают (`waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`, `getProperty`, `verify`, `getAppEnv`, `appLocale`, `appTranslate`), в таком случае сообщают об ошибке.

### `launch(appId[, profile][, timeout])` -> приложение

Запускает приложение из [`apps`](config.md#приложение-appsid) конфига и ждёт, пока оно подключится.

- `profile` задаёт полное имя (`"linux-debug"`) или суффикс (`"debug"`), см. [правила выбора](config.md#имена-профилей).
- `timeout` задаёт время ожидания, по умолчанию обычное. Подготовка и установка APK на Android в него не входят. Если приложение не подключилось вовремя, оно завершается, и команда сообщает об ошибке.
- Можно запустить несколько приложений или несколько экземпляров одного приложения. На одном устройстве Android повторный запуск того же приложения до закрытия первого считается ошибкой.
- Запущенное приложение не становится текущим автоматически. Чтобы выбрать его, вызовите [`use()`](#useapp).

```js
let editor = launch("editor");
let demo = launch("editor", "debug", 20);
let slow = launch("editor", 30);
```

### `use(app)`

Делает приложение текущим. Следующие команды ищут идентификаторы в нём. Без `use()` команды с идентификатором завершаются ошибкой `No current AUT selected`.

### `close(app)`

Просит приложение закрыться и ждёт в течение обычного времени ожидания.

- Если приложение за это время не закрылось, оно завершается принудительно. Это ошибка, и `appState()` вернёт `AppState.Failed`. На Android такое зависание не обнаруживается.
- Если приложение упало раньше, это тоже ошибка.
- Если приложение уже закрылось само или упало во время самого закрытия, ошибки нет.

### `waitForClose(app[, timeout])`

Ждёт, пока приложение закроется само, например после выбора «Выход» в меню. Команда сообщает об ошибке, если приложение упало, всё ещё работает или закрыто из-за сбоя другого приложения.

```js
triggerAction("exit_action");
waitForClose(editor, 10);
```

### `appState(app)` -> `AppState`

Возвращает текущее состояние без ожидания.

| Значение | Что произошло |
|---|---|
| `AppState.Running` | Приложение работает |
| `AppState.Closed` | Приложение закрылось |
| `AppState.Failed` | Приложение упало, не закрылось вовремя или связь с ним потеряна |

Завершение с ненулевым кодом в обход Qt, например через `std::exit(1)`, тоже считается падением. После обычного выхода из цикла событий Qt (`QCoreApplication::exit(1)`) код может не учитываться.

Если `appState()` вернула `AppState.Failed`, qtiva считает, что сценарий знает о сбое. Из-за этого приложения он в конце уже не упадёт. Если сбой должен провалить тест, проверьте состояние через [`assert`](#assertcondition-message).

### `appPlatform(app)` -> `Platform`

Возвращает платформу приложения в виде `Platform.Linux`, `Platform.MacOS`, `Platform.Windows` или `Platform.Android`. Команда работает и после закрытия приложения.

```js
if (appPlatform(editor) === Platform.Android) {
    touchClick("menu_button");
}
```

### `appLocale([app])` -> строка

Возвращает локаль приложения (`QLocale()` в Qt), по умолчанию текущего, например `"ru_RU"`. Язык интерфейса может быть другим, например если перевод не загружен или язык выбран в настройках приложения. Для проверки надписей используйте [`appTranslate`](#apptranslateapp-context-text---строка).

### `appTranslate([app, ]context, text)` -> строка

Переводит строку переводами, которые сейчас загружены в приложении, по умолчанию в текущем. Так один сценарий проверяет надписи при любом языке интерфейса.

- `context` - контекст перевода. Для `tr()` это имя класса вместе с пространством имён, для `qsTr()` это имя файла без `.qml`. Контекст указан в файле `.ts`.
- `text` - исходная строка из `tr()` или `qsTr()`.
- Если перевода нет или контекст указан неверно, возвращается `text`. Ошибки при этом нет.
- Строки с числом (`%n`), с пояснением (`disambiguation`) и переводы по идентификатору (`qsTrId`) не поддерживаются.

```js
verify("status", "text", appTranslate("MainWindow", "Ready"));
```

## Ожидание и поиск

### `waitFor(id[, timeout])` -> ссылка

Ждёт, пока объект станет видимым и доступным. Принимает только идентификатор. Для окна QML (`Window`, `ApplicationWindow`) команда всегда завершается ошибкой, поскольку у окна нет свойства `enabled`. Используйте [`waitForCreation`](#waitforcreationid-timeout---ссылка). По той же причине командам мыши, касаний и клавиатуры нужно передавать не само окно, а элемент внутри него.

### `waitForCreation(id[, timeout])` -> ссылка

Ждёт появления объекта, даже если он не виден. Принимает только идентификатор.

```js
let okButton = waitFor("ok_button", 20);
buttonClick(okButton);
```

### `findDelegate(view, query[, timeout])` -> ссылка

Находит в QML-списке первый делегат с нужными свойствами.

### `findDelegates(view, query[, timeout])` -> массив ссылок

Ждёт, пока найдётся хотя бы один такой делегат, и возвращает все подходящие. Если за время ожидания не нашлось ни одного, команда завершается ошибкой, а не возвращает пустой массив.

- `view` принимает `ListView`, `GridView`, `PathView` или `Repeater`.
- `query` - непустой объект, в котором указаны свойства делегата и их значения. Совпасть должны все. Сравнение работает как в [`verify`](#verifytarget-property-expected-timeout).
- Список прокручивается к строкам, которых ещё нет на экране. Порядок строк соответствует модели.
- Если свойства нет ни у одного делегата, команда сообщает об ошибке.
- Ссылка остаётся привязанной к строке при её перемещении. Если строку удалили, модель сбросили (`modelReset`) или заменили другой, команда с этой ссылкой завершится ошибкой.
- Если модель не наследует `QAbstractItemModel`, например задана числом или массивом, запоминается номер строки. Отслеживать её перемещение нельзя.
- `view` не может быть делегатом, который нашла эта же команда.

```js
let row = findDelegate("contacts", { name: "Yana", online: true });
mouseClick(row);

for (let item of findDelegates("contacts", { online: true })) {
    verify(item, "enabled", true);
}
```

## Кнопки

Команды работают с `QAbstractButton` (`QPushButton`, `QCheckBox`, `QRadioButton`, `QToolButton` и другие) и QML `AbstractButton` (`Button`, `CheckBox`, `RadioButton`, `Switch`, `MenuItem`, `TabButton` и другие). Левая кнопка мыши нажимается в центре объекта.

| Команда | Что делает |
|---|---|
| `buttonClick(target[, modifiers])` | Щёлкает |
| `buttonDblClick(target[, modifiers])` | Щёлкает дважды |
| `buttonPress(target[, modifiers])` | Нажимает и отпускает в стороне от кнопки, щелчка не происходит |
| `buttonHold(target, holdMs)` | Нажимает, удерживает `holdMs` миллисекунд и отпускает |

`holdMs` задаётся целым числом от 1. Время удержания прибавляется ко времени ожидания.

### `checkButton(target, checked)`

Приводит кнопку к нужному состоянию. Если она уже в нём, щелчка не будет.

- При значении `true` или `false` кнопка должна быть `checkable`. Команда делает один щелчок и не проверяет результат.
- Значения `CheckState.Unchecked`, `CheckState.PartiallyChecked`, `CheckState.Checked` доступны только для флажка с тремя состояниями (`tristate`). Команда делает до двух щелчков и сообщает об ошибке, если нужное состояние не получено.

```js
buttonClick("ok_button");
buttonClick("list_button", "Ctrl+Shift");
buttonHold("record_button", 1500);
checkButton("autosave", true);
checkButton("select_all", CheckState.PartiallyChecked);
```

## Мышь

### `mouseClick(target[, button[, x, y]][, modifiers])`
### `mouseDblClick(target[, button[, x, y]][, modifiers])`

Выполняют щелчок и двойной щелчок по объекту. В QtWidgets это любой виджет (`QWidget`), в QtQuick любой элемент (`Item`). Те же объекты подходят для `mouseHold`, `wheelEvent` и [касаний](#касания).

- `button` принимает `MouseButton.*`. По умолчанию используется левая кнопка.
- `x` и `y` задают точку относительно левого верхнего угла объекта. По умолчанию это центр. Координаты указываются вместе и только после `button`.

```js
mouseClick("canvas");
mouseClick("canvas", "Shift");
mouseClick("canvas", MouseButton.RightButton);
mouseClick("canvas", MouseButton.LeftButton, 10, 25, "Ctrl");
```

В приложениях на QtWidgets щелчок правой кнопкой не открывает контекстное меню.

### `mouseHold(target, button, x, y, holdMs)`

Нажимает в указанной точке, удерживает кнопку и отпускает её.

### `wheelEvent(target, dx, dy[, angleDx, angleDy][, modifiers])`

Прокручивает колесо мыши в центре объекта. `dx` и `dy` задают прокрутку в пикселях (`pixelDelta`), а `angleDx` и `angleDy` - угол поворота колеса (`angleDelta`, обычный шаг равен 120). Углы указываются вместе, по умолчанию равны 0.

```js
wheelEvent("page", 0, 0, 0, -120);
wheelEvent("map", 0, 0, 0, 120, "Ctrl");
```

### Команды для `MouseArea`

Команды работают только с QML `MouseArea` и используют левую кнопку в центре объекта.

| Команда | Что делает |
|---|---|
| `mouseAreaClick(target[, modifiers])` | Щёлкает |
| `mouseAreaDblClick(target[, modifiers])` | Щёлкает дважды |
| `mouseAreaPress(target[, modifiers])` | Нажимает и отпускает в стороне |
| `mouseAreaHold(target, holdMs)` | Нажимает, удерживает `holdMs` миллисекунд и отпускает |

### `clickOutside(popup[, button])`

Щёлкает за пределами всплывающего окна QML (`Popup`, `Menu`, `Dialog`, `Drawer`), чтобы закрыть его. Ждёт полного открытия окна и находит свободное место. Если такого места нет, сообщает об ошибке. Закрылось ли окно, не проверяет.

## Касания

| Команда | Что делает |
|---|---|
| `touchClick(target[, x, y])` | Касается |
| `touchDblClick(target[, x, y])` | Касается дважды |
| `touchHold(target, x, y, holdMs)` | Касается, удерживает `holdMs` миллисекунд и отпускает |

`x` и `y` указываются вместе. В `touchClick` и `touchDblClick` по умолчанию берётся центр объекта.

## Текст и клавиши

### `setText(target, text[, position[, column]])`

Заменяет текст поля. Команда выделяет и удаляет весь текст, затем набирает новый. Пустая строка очищает поле.

### `typeText(target, text[, position[, column]])`

Набирает текст, ничего не удаляя.

В обеих командах `\n` в тексте вызывает нажатие Return, а `\t` вызывает нажатие Tab. Команды работают с `QLineEdit`, `QTextEdit`, `QPlainTextEdit`, полями со счётчиком (`QAbstractSpinBox`), `TextField`, `TextArea`, `TextInput`, `TextEdit`, а также с `QComboBox`, `ComboBox` и `SpinBox` из QML, если они редактируемые (`editable`).

В полях даты и времени (`QDateTimeEdit`) `setText` сразу задаёт значение. Текст должен соответствовать формату поля, пустая строка считается ошибкой. Формат часто зависит от языка системы, поэтому на другом компьютере такой сценарий может упасть. `typeText` вводит символы по одному, и из-за разделителей вроде `-` и `:` дата может получиться неверной без сообщения об ошибке. Надёжнее использовать [`setValue`](#setvaluetarget-value-second), которому нужна дата в формате ISO.

### `keyEvent(target, key[, position[, column]])`

Нажимает клавишу или сочетание клавиш в объекте, например `"Return"`, `"Esc"`, `"F5"`, `"Ctrl+S"`. Названия соответствуют `QKeySequence`. Из последовательности вроде `"Ctrl+K, Ctrl+C"` берётся только первое сочетание.

### Редактор ячейки

При указании `position` объектом служит список, таблица или дерево, а клавиши получает редактор открытой ячейки. Редактор нужно открыть заранее, например двойным щелчком. Если поле ввода видно в ячейке постоянно, открывать его не нужно. `position` и `column` задаются как в [delegateClick](#списки-таблицы-и-деревья), но искать ячейку по тексту нельзя. `PathView` не поддерживается.

```js
setText("name_field", "Anna");
keyEvent("name_field", "Return");

delegateDblClick("table", [2, 1]);
setText("table", "42", [2, 1]);
keyEvent("table", "Return", [2, 1]);
```

## Значения

### `setValue(target, value[, second])`

| `value` | Объекты |
|---|---|
| Число | `QSlider`, `QScrollBar`, `QDial` и другие `QAbstractSlider`, а также `QSpinBox`, `QDoubleSpinBox` и QML `Slider`, `Dial`, `SpinBox` |
| Число от 0 до 1 | QML `ScrollBar`, задаёт его `position` |
| Два числа | QML `RangeSlider`, нижняя и верхняя границы |
| Строка с датой или временем ISO | `QDateTimeEdit`, `QDateEdit`, `QTimeEdit`, `QCalendarWidget` (только дата) |
| Строка | QML `SpinBox`. Текст разбирает его функция `valueFromText` |

Если у QML `SpinBox` задана своя `valueFromText`, указывайте значение так, как оно отображается на экране, например `"50%"` или `1.5`. Без неё подходят только целые числа.

У `QAbstractSlider` и `QSpinBox` дробная часть отбрасывается. Какое значение получилось в итоге, команда не проверяет. Если это важно, добавьте `verify`.

Если передать в `QDateTimeEdit` только дату, время станет `00:00`. Если передать только время (`"10:30:00"`), дата не изменится.

```js
setValue("volume", 70);
setValue("price_range", 100, 500);
setValue("start_date", "2026-12-31");
setValue("start_time", "2026-12-31T10:30:00");
```

### `changeValue(target, type)`

Меняет значение на шаг или доводит его до минимума или максимума. Из элементов QtQuick команда работает только со `SpinBox`. Для `Slider`, `Dial`, `RangeSlider` и `ScrollBar` из QtQuick задайте значение через [`setValue`](#setvaluetarget-value-second).

| Объекты | Допустимые `ChangeType` |
|---|---|
| `QSlider`, `QScrollBar`, `QDial` и другие `QAbstractSlider` | `Up`, `Down`, `SingleStepAdd`, `SingleStepSub`, `PageStepAdd`, `PageStepSub`, `ToMinimum`, `ToMaximum` |
| `QSpinBox`, `QDoubleSpinBox`, QML `SpinBox` | `Up`, `DblUp`, `Down`, `DblDown` |

`Up` и `Down` у `QAbstractSlider` соответствуют `SingleStepAdd` и `SingleStepSub`. `DblUp` и `DblDown` изменяют значение на два шага.

```js
changeValue("volume", ChangeType.PageStepAdd);
changeValue("count", ChangeType.DblUp);
```

## Выбор элементов

Нумерация начинается с 0. Если указать текст, выбирается первый элемент с таким текстом. Если указать текст и номер, элемент выбирается по номеру, а текст проверяется. Неверный номер или текст сразу вызывает ошибку без ожидания.

### `selectItem(target, index | text[, index])`

Выбирает элемент в `QComboBox`, QML `ComboBox` или `Tumbler`. Для `Tumbler` можно указать только номер.

Команда меняет `currentIndex` без открытия списка. Сигнал `activated` возникает только при действиях пользователя, поэтому команда его не вызывает.

### `selectTabItem(target, index | text[, index])`

Выбирает вкладку в `QTabBar`.

### `selectViewItem(target, index)`

Выбирает страницу в QML `SwipeView` или элемент в `PathView`. Указать можно только номер.

```js
selectItem("color", 2);
selectItem("color", "Red");
selectItem("color", "Red", 2);
selectTabItem("tabs", "Settings");
selectViewItem("pages", 1);
```

## Списки, таблицы и деревья

Ячейка задаётся одним из способов.

| Запись | Что значит |
|---|---|
| `5` | Строка списка |
| `[row, column]` | Ячейка таблицы |
| `[0, 2, 1]` | Строка дерева, заданная путём по строкам от корня |
| `[0, 2, 1], 3` | Та же строка дерева и столбец 3. Столбец отдельно указывается только для дерева |
| `"text"` | Первая видимая ячейка с таким текстом |
| `"text", 5` | Строка 5 с проверкой текста. Для таблицы и дерева аналогичная запись `"text", [2, 1]`, для столбца дерева `"text", [0, 2, 1], 3` |

Нумерация начинается с 0 и соответствует модели. Поиск по тексту доступен только для виджетов, а QML-списки принимают только номера. Ячейка в скрытой строке или внутри свёрнутого узла недоступна, поэтому команда ждёт её появления. Список сам прокручивается к ячейке. Для `PathView` сначала выберите элемент через [`selectViewItem`](#selectviewitemtarget-index), если его нет на экране.

### `delegateClick(view, cell...)`
### `delegateDblClick(view, cell...)`

Выполняют щелчок и двойной щелчок левой кнопкой по ячейке. Работают с `QAbstractItemView` (`QListView`, `QTableView`, `QTreeView` и другие) и QML `ListView`, `GridView`, `PathView`, `TableView`, `TreeView`.

```js
delegateClick("files", 5);
delegateClick("files", "readme.txt");
delegateClick("files", "readme.txt", 5);
delegateDblClick("table", [2, 1]);
delegateClick("tree", [0, 2, 1], 3);
```

### `expandDelegate(tree, node...)`
### `collapseDelegate(tree, node...)`

Разворачивают и сворачивают узел `QTreeView` или QML `TreeView`. Узел задаётся как ячейка, но без столбца. Перед действием команда ждёт, пока у узла появятся дочерние строки.

```js
expandDelegate("tree", [0]);
expandDelegate("tree", [0, 2]);
collapseDelegate("tree", "Documents");
```

### `setSelection(view, ranges[, current[, column]])`

Выделяет ячейки в `QAbstractItemView`, прежнее выделение снимается.

`ranges` содержит непустой массив диапазонов.

| Поле | Что это |
|---|---|
| `rows` | **Обязательное.** Строки: номер, `[первая, последняя]` или `"ALL"` |
| `columns` | **Обязательное для таблицы и дерева.** Столбцы в том же виде. Для списка не указывается |
| `parent` | **Только для дерева.** Путь к родителю. По умолчанию берётся верхний уровень |

`current` и `column` задают текущую ячейку, как в `delegateClick`, но только номерами. Вид должен разрешать такое выделение. При `SingleSelection` можно выделить одну ячейку. В диапазоны и `"ALL"` входят также скрытые строки и строки внутри свёрнутых узлов.

```js
setSelection("files", [{ rows: [1, 4] }]);
setSelection("table", [{ rows: 0, columns: "ALL" }, { rows: [3, 5], columns: [0, 1] }], [5, 1]);
setSelection("tree", [{ parent: [0], rows: "ALL", columns: 0 }]);
```

### `clearSelection(view)`

Снимает выделение в `QAbstractItemView`.

### `undoCommand(view, row | text[, row])`

Щёлкает по строке `QUndoView` и возвращает приложение к этому состоянию. Строка 0 соответствует состоянию до первой команды.

## Меню, диалоги, окна

### `triggerAction(action[, checked])`

Вызывает `QAction` или QML `Action`. Ждёт, пока действие станет доступным, а для `QAction` ещё и видимым. При передаче `checked` действие должно быть `checkable`. Если оно уже в нужном состоянии, ничего не произойдёт. Если после вызова состояние не совпало с `checked`, команда сообщает об ошибке.

```js
triggerAction("save_action");
triggerAction("show_grid_action", true);
```

### `closeDialog(target)`

Закрывает любой объект с методом `close()`, например `QDialog`, QML `Dialog`, `Popup`, `Menu` или `Drawer`.

### `closeWindow(target)`

Закрывает окно. В QtWidgets это виджет верхнего уровня, например `QMainWindow` или `QDialog`, в QtQuick это `Window` или `ApplicationWindow`.

Обе команды только запрашивают закрытие и не ждут результата. Если важно убедиться, что окно закрыто, проверьте свойство `visible` через `verify`. Этот способ не подходит для окна, которое удаляется при закрытии.

## Свойства и проверки

### `getProperty(target, name)` -> значение

Читает свойство объекта сразу, без ожидания нужного значения. Если свойства нет, возвращает `undefined`. Перечисления возвращаются числом. Значение неподдерживаемого типа вызывает ошибку.

### `verify(target, property, expected[, timeout])`

Ждёт, пока значение свойства совпадёт с `expected`. Если время ожидания истекло, сообщает об ошибке с фактическим и ожидаемым значениями. Ошибка возникает сразу, если свойства нет, его тип не поддерживается или ожидаемое значение для него невозможно, например неизвестное имя перечисления.

В таблице показано, как значения свойств выглядят в сценарии.

| Тип в Qt | Значение в JavaScript |
|---|---|
| `bool`, числа, `QString` | `true` или `false`, число, строка. Строка `"5"` не равна числу `5` |
| Перечисление | Число. В `verify` можно указать имя, например `"AlignLeft"` |
| Флаги | Число. В `verify` можно перечислить имена через `\|`, например `"AlignLeft\|AlignTop"` |
| `QUrl` | Строка |
| `QPoint`, `QSize`, `QRect` | `{x, y}`, `{width, height}`, `{x, y, width, height}` |
| `QColor` | `"#rrggbb"` или `"#aarrggbb"`. В `verify` можно указать и `"red"` |
| `QDate`, `QTime`, `QDateTime` | Строка ISO, время с миллисекундами, например `"10:30:00.000"`. `QDateTime` возвращается в UTC, при сравнении учитывается момент времени |
| Списки и словари | Массив и объект, сравниваются целиком |
| Пустой указатель, недопустимый цвет, дата или время | `null` |

Ссылки на другие объекты, `QByteArray`, `QFont` и другие типы вне таблицы не поддерживаются. Также не поддерживаются `NaN`, бесконечность и целые числа больше 2^53 - 1 по модулю.

```js
verify("status", "text", "Ready");
verify("status", "text", "Done", 30);
verify("panel", "geometry", { x: 0, y: 0, width: 200, height: 100 });
let count = getProperty("list", "count");
```

### `assert(condition[, message])`

Останавливает сценарий с ошибкой, если `condition` равно `false`. Условие должно быть `true` или `false`. Число, `undefined` и другие значения тоже вызывают ошибку. `message` - строка с пояснением.

```js
assert(getProperty("list", "count") > 3, "the list is too short");
```

## Окружение и время

### `getEnv(name)` -> строка

Читает переменную окружения самой qtiva без обращения к приложению. Если переменная не задана, возвращает `undefined`.

### `setEnv(name, value)`
### `unsetEnv(name)`

Меняют или удаляют переменную в окружении самой qtiva. Приложения на Linux, macOS и Windows, которые запустятся после вызова, получат изменённое окружение.

- `value` - строка, в том числе пустая. На Windows пустое значение удаляет переменную.
- В конце сценария прежние значения возвращаются.
- Изменение действует и на саму qtiva: `getEnv` вернёт новое значение, а переменные вроде `PATH` и `HOME` влияют на поиск программ и файлов, нужных для запуска приложений.
- Окружение уже запущенных приложений не меняется. Приложения на Android не получают окружение qtiva.
- Если переменная задана в `env` конфига или в `.env`, приложение получит значение оттуда.
- Изменения не влияют на [`${VAR}`](config.md#переменные-var) в конфиге, поскольку конфиг уже прочитан.
- Имена с префиксом `QTIVA_` зарезервированы.

### `getAppEnv([app, ]name)` -> строка

Читает переменную окружения запущенного приложения, по умолчанию текущего. Если переменная не задана, возвращает `undefined`.

```js
setEnv("APP_LANG", "ru");
let editor = launch("editor");
assert(getAppEnv(editor, "APP_LANG") === "ru");
```

### `sleep(seconds)`

Приостанавливает сценарий. Для ожидания нужного состояния используйте [`waitFor`](#waitforid-timeout---ссылка) или [`verify`](#verifytarget-property-expected-timeout).

### `setDefaultTimeout(seconds)`

Меняет время ожидания до конца этого сценария.

## Константы

| Объект | Значения |
|---|---|
| `MouseButton` | `NoButton`, `LeftButton`, `RightButton`, `MiddleButton`, `BackButton`, `ForwardButton` |
| `CheckState` | `Unchecked`, `PartiallyChecked`, `Checked` |
| `ChangeType` | `Up`, `DblUp`, `Down`, `DblDown`, `SingleStepAdd`, `SingleStepSub`, `PageStepAdd`, `PageStepSub`, `ToMinimum`, `ToMaximum` |
| `AppState` | `Running`, `Closed`, `Failed` |
| `Platform` | `Linux`, `MacOS`, `Windows`, `Android` |

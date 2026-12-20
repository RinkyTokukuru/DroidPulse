# Разработка DroidPulse

[О программе](../README.md) · [Подготовка выпуска](RELEASING.md) · [Лицензия](../LICENSE)

DroidPulse — приложение для Windows x64 на C++20 и Qt Widgets. Оно запускает инструменты Android через QProcess, загружает компоненты по HTTPS через Qt Network и хранит сеансы в SQLite. Приложение на Android работает в отдельном окне эмулятора или на подключённом телефоне.

## Первая сборка

Нужны CMake 3.24 или новее, Ninja, Qt 6.10 для MinGW x64 и соответствующий компилятор. Для проверенной сборки использовались Qt 6.10.1 и MinGW 13.1.0. В комплекте Qt нужны Widgets, SQL с плагином SQLite, Concurrent, SVG, Network и Test. Для упаковки используется системный `tar.exe`, для распаковки обновлений DroidPulse — zlib из MinGW.

Если Qt установлен в `C:\Qt` со стандартной структурой каталогов, откройте PowerShell в корне проекта.

```powershell
cmake --preset win64
cmake --build --preset win64
ctest --preset win64
```

Пресет `win64` содержит пути к Qt 6.10.1, MinGW 13.1.0 и Ninja. Если ваши пути отличаются, используйте [пресет win64-env](../CMakePresets.json). Укажите корневые каталоги Qt и MinGW, а также папку с `ninja.exe`. При смене комплекта `--fresh` заново создаст кэш CMake в папке сборки.

```powershell
$env:QTDIR = 'C:\Qt\6.10.1\mingw_64'
$env:MINGW_ROOT = 'C:\Qt\Tools\mingw1310_64'
$env:PATH = "C:\Qt\Tools\Ninja;$env:PATH"
cmake --fresh --preset win64-env
cmake --build --preset win64-env
ctest --preset win64-env
```

Оба варианта создают `build/win64/DroidPulse.exe` и `build/win64/DroidPulse.version`. Пресет задаёт окружение внутри CMake и CTest. Для самостоятельного запуска EXE из папки сборки добавьте каталоги `bin` Qt и MinGW в PATH текущего терминала или [соберите переносимый комплект](RELEASING.md). Для проверки замены файлов используйте распакованный комплект, в котором есть манифест `DroidPulse.files`.

## Где искать код

| Задача | Точка входа |
| --- | --- |
| Изменить запуск и аргументы командной строки | [main.cpp](../src/main.cpp) |
| Изменить окно, навигацию и оформление | [window.cpp](../src/window.cpp), [appearance.cpp](../src/appearance.cpp) |
| Настроить профили AVD, выбор SDK и хранение параметров | [platform.cpp](../src/platform.cpp) |
| Обновить список компонентов, загрузку и проверку архивов | [installer.cpp](../src/installer.cpp), [setup.cpp](../src/setup.cpp) |
| Изменить настройки обновлений и проверку GitHub Releases | [updatespanel.cpp](../src/updatespanel.cpp), [releases.cpp](../src/releases.cpp) |
| Изменить проверку ZIP, замену файлов или перезапуск | [updatearchive.cpp](../src/updatearchive.cpp), [updatefiles.cpp](../src/updatefiles.cpp), [updateprocess.cpp](../src/updateprocess.cpp) |
| Изменить работу с ADB, AAPT2 и эмулятором | [android.cpp](../src/android.cpp), [android_parsers.h](../src/android_parsers.h) |
| Изменить фильтрацию журнала и подсказки при ошибках | [diagnostics.cpp](../src/diagnostics.cpp) |
| Изменить хранение, восстановление и экспорт сеансов | [history.cpp](../src/history.cpp) |

## Проверки

CTest проверяет управление Android, разбор журнала, историю, окно приложения, установщик и выбор запущенного устройства. Тесты обновлений проверяют ответы GitHub на локальных примерах, распаковку ZIP, замену файлов и откат. Интерфейс запускается через Qt offscreen. Локальные имитаторы ADB и эмулятора позволяют проверить сценарии подключения без телефона. Сетевые тесты выключены в CTest. Если демонстрационный APK или инструменты Android недоступны, связанные с ними проверки пропускаются.

<details>
<summary>Как собрать демонстрационный APK</summary>

В [tests/fixture](../tests/fixture) находятся манифест и код маленького Android-приложения. В нём можно ввести текст, записать сообщение в журнал и вызвать контролируемое исключение. Для сборки нужны JDK 17, Android SDK Platform 34 и Build-Tools 36.0.0. Встроенный установщик пользовательской версии не скачивает JDK и файл `android.jar`.

Укажите `JAVA_HOME` и `ANDROID_HOME` или передайте пути параметрами `-JavaHome` и `-Sdk` в [сценарий сборки](../scripts/fixture.ps1).

```powershell
.\scripts\fixture.ps1
ctest --preset win64-env -R '^(android|desktop)$'
```

APK и локальный тестовый ключ появятся в `build/fixture`. Этот ключ предназначен только для демонстрационного приложения.

</details>

<details>
<summary>Как проверить приложение на эмуляторе</summary>

Выберите отдельный тестовый профиль `APK_Lab_34_AOSP` или `APK_Lab_34` и дождитесь полной загрузки Android. Укажите в `ANDROID_HOME` SDK с ADB, AAPT2 и нужным образом. Для автоматической подготовки через установленный sdkmanager есть [setup-android.ps1](../scripts/setup-android.ps1). Параметр `-Mode Light` выбирает AOSP, `-Mode Compatible` — Google APIs. Параметр `-IncludeFixtureTools` добавляет платформу 34. Сценарий устанавливает SDK в подпапку `sdk` каталога данных.

Сначала проверьте серийный номер. В примере указан `emulator-5582`. Тест установит пакет `dev.apklab.fixture`, введёт текст, воспроизведёт вылет, перезапустит приложение, повернёт экран и проверит историю и экспорт.

```powershell
& "$env:ANDROID_HOME\platform-tools\adb.exe" devices
$env:APKLAB_TEST_EMULATOR = 'emulator-5582'
try {
    ctest --preset win64-env -R '^desktop$'
} finally {
    $env:APKLAB_TEST_EMULATOR = $null
}
```

Переменная `APKLAB_TEST_VIEWS=1` включает дополнительные снимки окон в папке `build`. Перед публикацией проверьте, что на снимках нет локальных путей и личных данных.

</details>

<details>
<summary>Как проверить реальные загрузки</summary>

Эти тесты запускаются напрямую из `build/win64/installer_test.exe` с настроенными Qt и MinGW в PATH и ранее лицензированным SDK в `ANDROID_HOME`.

- Функция `googleDownload` при `APKLAB_TEST_GOOGLE=1` скачивает Platform-Tools и Build-Tools во временную папку.
- Функция `aospDownload` при `APKLAB_TEST_AOSP=1` устанавливает образ AOSP в указанный SDK, если все общие компоненты уже есть и папка образа свободна. Для неё выделите тестовый SDK, место для распаковки и время на загрузку около 721 МБ.

</details>

## Изоляция данных

При новой установке используется `%LOCALAPPDATA%\DroidPulse\DroidPulse`. Существующие данные APK Lab могут открыться в прежнем каталоге. Для совместимости имена профилей AVD и переменные `APKLAB_DATA` и `APKLAB_TEST_*` сохранены.

Чтобы тестовые сеансы не появились в обычной истории, задайте `APKLAB_DATA` до запуска программы. В этой папке будут `history.sqlite`, `settings.ini`, снимки, профили AVD и установленный через мастер SDK. Ключ `--init-avd` подготавливает профиль без запуска телефона. Ключ `--snapshot <путь.png>` сохраняет вид окна и завершает программу. Обычный запуск принимает путь к одному APK.

На чистом профиле приложение проверяет обновления в `RinkyTokukuru/DroidPulse`. Для испытания другого источника используйте только доверенный публичный репозиторий и отдельный каталог данных. Пустой сохранённый адрес отключает запросы обновлений.

Перед отправкой изменений проверьте `git diff --cached --stat`. В репозиторий входят исходники тестового приложения и проверенные иллюстрации для README. Сгенерированные APK, образы, ключи, журналы и база сеансов остаются на компьютере.

# Разработка DroidPulse

DroidPulse запускает APK на устройстве Android и записывает ход проверки.
Начните с @ref LabWindow "главного окна", если интересует действие пользователя,
или с @ref AndroidController "контроллера Android", если нужно проследить команду до устройства.

## Карта проекта

| Задача | Раздел | С чего начать |
|---|---|---|
| Найти каталог данных и ключи настроек | @ref core | Lab::dataRoot(), Lab::settingsPath(), Lab::SettingsKeys |
| Проверить время ожидания команды Android | @ref android | Lab::Android::Timeouts, Adb::command(), ProcessRunner::run() |
| Найти пакет по ID и проверить файлы образа | @ref images | Lab::ImageCatalog, Lab::AndroidImage |
| Проверить состав SDK и объём загрузки | @ref setup | SetupDialog, SdkInstaller |
| Управлять системными образами | @ref setup | SystemImagesDialog, Lab::SystemImageManager |
| Разобрать APK или найти нужный телефон | @ref android | ApkAnalyzer, Adb, Emulator |
| Изменить шаблон, сохранить или выбрать профиль | @ref profiles | ProfilesPage, Lab::ProfileManager, Lab::Profile |
| Проверить ход сеанса | @ref session | SessionController::start(), SessionController::finish() |
| Проверить выбор языка | @ref core | Lab::installTranslations(), Lab::initializeLanguagePreference(), Lab::setLanguage() |
| Изменить тему | @ref window | SettingsPage, UiLab::setTheme() |
| Изменить страницу или поведение кнопки | @ref window | LabWindow::bindPages(), OverviewPage |
| Проследить удаление записи из библиотеки APK | @ref history | LibraryPage::removeRequested(), SessionStore::removeApk(), History::Repository::removeApk() |
| Проследить выбор строки и открытие снимка | @ref window | LibraryPage, HistoryPage, SessionReview, ScreenshotDialog |
| Найти причину вылета | @ref diagnostics | DiagnosticsStream, Diagnostics::Analyzer, LogPanel |
| Проследить сохранение и выгрузку сеанса | @ref history | SessionStore, History::Repository |
| Проверить переход на новую версию | @ref updates | UpdateButton, InstallDialog, Updates::Releases |
| Воспроизвести проблему локально | @ref tests | SessionTest, ThemeTest, LocalizationTest, DesktopTest |

Lab::profilesPath() и Lab::historyPath() возвращают пути к профилям и истории в каталоге данных.
Lab::defaultSdkPath() и Lab::defaultAvdPath() задают исходные пути. Для выбранного SDK,
в том числе внешнего, используйте Lab::adbPath() и Lab::emulatorPath().

## Выбор образа Android

Lab::ImageCatalog::all() возвращает десять пакетов x86_64 для Android 12–16.
Для каждого уровня API (31, 33, 34, 35, 36) доступны AOSP и Google APIs.
ProfilesPage показывает один список «Образ Android». В SystemImagesDialog можно
искать и сортировать пакеты. Выбор сохраняется по идентификатору, даже если порядок строк меняется.
Lab::Profile и Lab::Config получают метаданные через Lab::ImageCatalog::get().

Lab::Config::avdError() сверяет метаданные устройства до запуска. Разным образам
нужны разные AVD. Lab::Config::imageInstalled() учитывает абсолютный путь образа
во внешнем SDK. Для проверки файлов используется Lab::AndroidImage::complete().
Перед удалением учитываются зависимые AVD, даже если они выключены.

В `profiles.json` формата 4 и в новых снимках управляемого AVD `imageId` обозначает
выбранный пакет. В поле `api` снимка попадает только фактическое показание Android.
Lab::Profile::sessionImageId() читает и прежние снимки. При сохранении профилей
файлы форматов 1–3 переходят в формат 4. Исходные записи сеансов сохраняются.

## Обновление программы

UpdateButton находится в строке состояния. При запуске он проверяет стабильный выпуск
в `RinkyTokukuru/DroidPulse` не чаще раза в сутки. Источник задаёт Updates::Releases::repository().
Кнопка видна при наличии более новой версии. Перед установкой требуется согласие пользователя.
В Updates::Limits заданы сроки ожидания и ограничения размера. При выборе выпуска
и перед распаковкой действует общий предел для ZIP в 128 МиБ.

## Выбор профиля

В ProfilesPage можно подготовить условия без запуска Android. Lab::ProfileManager::save()
назначает собственному профилю постоянный UUID. При переименовании он сохраняется.
Lab::ProfileManager::setDefault() назначает выбор для следующего запуска DroidPulse.
Служебная команда `--init-avd` вызывает Lab::ProfileManager::prepareDefaultAvd().
Она готовит AVD того же профиля по умолчанию без старта эмулятора.
Lab::Config::savePaths() записывает общие пути SDK и AVD, сохраняя выбор профиля.
Lab::Config::hardwareError() проверяет память, число ядер, обе стороны экрана и DPI
по границам из Lab::Android::HardwareLimits. В редактируемом профиле нужны оба размера.

В поле «Разрешение экрана» доступны семь готовых размеров. Кнопка «⇄» меняет местами
ширину и высоту в черновике и списке, сохраняя DPI. Вариант «Пользовательское…»
открывает поля для чётных значений от 320 до 3840 пикселей. ProfilesPage::setScreenSize()
обновляет пару целиком, а ProfilesPage::showResolution() управляет списком и ручным вводом.
ProfilesPage::restoreScreenInput() возвращает незавершённый ввод при потере фокуса
и повторном показе вкладки «Устройство». В `profiles.json` сохраняются `width` и `height`.
Размер экрана применяется при следующем запуске остановленного AVD с выбранным профилем.

При выборе профиля LabWindow получает настройки через Lab::Profile::target().
Перед подготовкой SDK и запуском `launchProfileError` в `window.cpp` проверяет чтение
профилей, совместимость образа и параметры устройства. Два разных пакета на одном API
требуют разных имён AVD, даже если телефон ещё не создан. Из истории можно вернуть
прежний режим изоляции того же AVD при совпадении образа.
Перед запуском нового процесса эмулятора Lab::Config::prepareLaunch() проверяет явные
настройки оборудования и обновляет их у остановленного AVD. У нескольких профилей
с одним AVD общие данные и оборудование. Условия для сети и пакетов применяются
отдельно через EnvironmentPage.

Lab::AvdGuard::tryLock() проверяет занятость AVD при изменении оборудования
и при замене системного образа. В Windows оставшийся файл `multiinstance.lock`
не мешает обновлению, если его можно открыть монопольно. При замене образа
проверяются все зависимые устройства.

Lab::Profile::applyDefaults() заполняет только отсутствующие условия профиля.
Если ширина или высота не указаны в старых данных, Lab::Config::screenSize() читает
размеры AVD. До сохранения профиля эти подставленные числа оставляют настройки
устройства прежними.

## Как определяется устройство

Adb::scan() получает серийные номера, имена AVD и идентификаторы загрузки Android
из `/proc/sys/kernel/random/boot_id`. При изолированном запуске DroidPulse задаёт
`-read-only -no-snapshot` и принимает номер консоли нового процесса через `-report-console`.
В `isolated-runs.ini` под серийным номером сохраняются путь к индексу AVD и `boot_id`.
Emulator::acceptsDevice() разрешает повторное изолированное подключение при совпадении
имени AVD и этой записи, в том числе после перезапуска DroidPulse с прежним каталогом данных.
Это помогает различать загрузки на одном порту и не гарантирует безопасность недоверенного кода.

Adb::command() перепроверяет `boot_id` перед командами управления эмулятором.
При ошибке или несовпадении Adb::launchChanged() сообщает о потере цели.
В пределах одного снимка повторные чтения могут использовать уже проверенную метку.
Environment::inspect() сверяет имя AVD и ожидаемый API. В истории
EnvironmentPage::forSession() сравнивает фактические условия с выбранным профилем.
Несохранённые правки редактора не становятся параметрами сеанса.
EnvironmentPage::withMissingApps() сохраняет в черновике условия для отсутствующих
пакетов. После установки APK можно проверить предложенное состояние и применить его.
Lab::Android::Packages::services() перечисляет управляемые системные службы.
EnvironmentPage и Environment::packageAction() используют один список разрешений
Lab::Android::Packages::permissions. Для уведомлений интерфейс показывает пункт начиная с API 33.

## Страницы и таблицы

В `ui/window/library.ui` и `ui/window/history.ui` находятся разные наборы колонок и кнопок.
LibraryPage запоминает путь к APK, HistoryPage — идентификатор сеанса.
UiLab::setTableRows() восстанавливает выделение после обновления списка.
UiLab::profileDisplayName() различает одноимённые шаблоны и пользовательские профили.
UiLab::setRole() меняет свойство `styleRole` для селекторов QSS.

LibraryPage::eventFilter() запоминает путь к APK при открытии контекстного меню.
Для мыши используется строка под указателем, для клавиатуры — выделенная строка.
LabWindow::bindPages() связывает LibraryPage::apkRequested() с открытием файла,
LibraryPage::revealRequested() с выделением файла в Проводнике и
LibraryPage::removeRequested() с вызовом SessionStore::removeApk().
Удаление во время анализа отключает сохранение его результата до следующего открытия APK.

В очереди `StorageThread` History::Repository::removeApk() удаляет только строку
из `apps` по пути. Файл и записи сеансов сохраняются. Следующий запрос
SessionStore::refreshLibrary() читает список заново. По сигналу SessionStore::libraryReady()
его получают LibraryPage::setItems() и OverviewPage::showRecent().

В LogTable доступно до 20 000 последних строк журнала. Если под условия фильтра
не подошла ни одна запись, в таблице появляется сообщение об этом.
Для контекста отметок History::Repository::loadSession()
читает до 50 000 последних строк. В просмотре и экспорте History::MarkContext::range()
задаёт интервал в 30 секунд до отметки и 10 секунд после неё. Обе границы входят в выборку.
SessionReview показывает строки в пределах выборки. Кнопка под снимком и двойной щелчок
по миниатюре открывают ScreenshotDialog. Экспорт читает весь сохранённый сеанс.

## Выбор уровней журнала

Diagnostics::LogLevelPicker отображает шесть флажков и три готовых набора. Один
экземпляр задаёт выбор для следующего сеанса, другой меняет видимые строки журнала.
Lab::LogLevels::valid() проверяет маску от 1 до 63. Старые профили и снимки
преобразуют порог фильтра через Lab::LogLevels::fromThreshold(). В историю
по-прежнему поступают все сообщения.

## Путь одного сеанса

1. **Открытие APK.** LabWindow::openApk() передаёт файл в AndroidController::analyze().
   В `AndroidThread` ApkAnalyzer вызывает AAPT2. Результат возвращается сигналом AndroidController::analyzed().
   Окно сверяет путь и номер запроса, даже если тот же файл открыли повторно.
   ApkDetails следит за вычислением SHA-256 для своего открытия и обновляет сводку по готовности.
2. **Выбор устройства.** Emulator проверяет имя и режим запуска AVD
   и дожидается готовности Android. Повторное подключение не перезапускает телефон.
3. **Подготовка сеанса.** LabWindow::startSession() собирает SessionController::Request.
   SessionController::start() проверяет пакет и устройство. Для управляемого эмулятора
   контроллер запрашивает снимок через Environment::inspect(). На изолированном AVD
   проверяет отсутствие сторонних пакетов кроме проверяемого. При установке берёт версию из APK.
   При запуске без установки вызывает AndroidController::readInstalledVersion().
   Если получить `versionName` не удалось, поле останется пустым. Перед открытием новой записи
   контроллер запрашивает оставшиеся события предыдущего источника.
4. **Установка и запуск.** После SessionStore::startSession() контроллер отправляет
   SessionController::recordingStarted() и начинает мониторинг. Успешный сигнал
   DiagnosticsStream::monitorStarted() разрешает установку или запуск. При ошибке запуска
   Logcat или установки SessionController::finish() закрывает запись. Состояние
   @ref SessionController::State "Recording" означает, что идёт сбор, даже если процесс APK остановлен.
5. **Журнал и метрики.** В `DiagnosticsThread` Monitor читает Logcat и опрашивает процессы.
   Перед запуском и восстановлением Logcat, а также при каждом опросе эмулятора
   монитор сверяет `boot_id` в той же команде `adb shell`, которая читает данные.
   При смене загрузки DiagnosticsStream::launchChanged() сообщает контроллеру,
   что нужно завершить запись и снять выбор устройства.
   Diagnostics::Analyzer связывает строки с приложением. У DiagnosticsStream::batchReady()
   два подписчика. SessionController передаёт полные записи в SessionStore::addLogs(),
   а LogPanel обновляет таблицу. По сигналу AndroidController::metrics() контроллер
   присваивает измерению отметку времени для базы, графика и снимков.
6. **Завершение.** SessionController::finish() останавливает мониторинг, добавляет
   событие о завершении и вызывает SessionController::flush(). После передачи последних
   записей в очередь он вызывает SessionStore::finishSession() и очищает идентификатор.
   Сохранённый сеанс открывает SessionReview. Отчёт готовит History::exportReport().

## Язык приложения и отчётов

Lab::installTranslations() загружает оба каталога до создания окон. Если в `settings.ini`
нет явного выбора `ui/language`, включая прежний режим `system`, Lab::resolveLanguage()
учитывает первый язык интерфейса Windows. Русскому соответствует `ru`, остальным языкам — `en`.
После получения блокировки профиля Lab::initializeLanguagePreference() сохраняет код один раз.

В SettingsPage выбор «Русский» или «English» вызывает Lab::setLanguage(). После успешной
записи настройки открытые окна получают `QEvent::LanguageChange`. Формы обновляют подписи
через `retranslateUi()`, сохраняя поля ввода и состояние сеанса. Lab::languageCode()
возвращает язык вызывающего потока.

В каталоге `translations/` находятся два файла TS для Qt Linguist. Цель `update_translations`
обновляет их по русским строкам из `app/` и `ui/`. При обычной сборке `lrelease`
объединяет переводы с `qtbase`. Оба QM встроены в ресурсы `:/i18n/`.
LocalizationTest проверяет начальный выбор, смену языка в обеих темах и ошибку записи.
DiagnosticsTest::liveLanguageChange() проверяет паузу, фильтры и подробности строки.

Diagnostics::LogEntry::fromMap() и экспортёр вызывают Diagnostics::Analyzer::issueTitle().
Для новых записей используется код `issueId`, для старых — известный русский заголовок.
Неизвестный заголовок сохраняется. Текст Logcat и комментарии не переводятся.
SessionStore::exportSession() запоминает язык запроса. В потоке экспорта Lab::LanguageScope
сохраняет его на время вызова History::exportReport(). Это проверяется в
ReportExporterTest::localizedReportsPreserveRawData() при смене языка во время экспорта ZIP.

## Светлая и тёмная темы

В настройках пункт «Тема» меняет оформление открытых окон через UiLab::setTheme().
Выбор хранится в `settings.ini`, ключ `ui/theme`. При старте UiLab::applyTheme()
восстанавливает тёмную палитру для значения `dark`. Для `light`, неизвестного
значения и нового профиля используется светлая палитра. Тему справочника можно
изменить независимо кнопкой около поля поиска.

## Отладка асинхронных операций

Если результат приходит после смены устройства, проверьте Adb::command() и
Monitor::endMonitor(). У списка AVD отдельный механизм отмены в Adb::invalidateDiscovery().
После сборки выполните проверку из корня проекта в командной строке Windows (`cmd.exe`).
Для нестандартного комплекта Qt замените `win64` на `win64-env` во всех командах.

~~~bat
ctest --preset win64 -R "^(android|adb|emulator|routing|environment|session|diagnostics|analyzer|history|pages|environment_page|profiles_page)$" --output-on-failure
~~~

Если событие видно в журнале, но оно отсутствует в отчёте, проверьте порядок
SessionController::flush(), SessionStore::addLogs() и SessionStore::exportSession().
Очередь SessionStore выполняется в `StorageThread`. Экспорт открывает собственное
соединение и читает согласованный снимок данных.

## Файлы CMake

Корневой `CMakeLists.txt` задаёт версию DroidPulse, параметры компилятора,
зависимости и каталоги вывода. Исходники, формы и ресурсы регистрируйте
в `app/CMakeLists.txt` для `lab` или `desktop`. Наборы Qt Test добавляйте
в `tests/CMakeLists.txt` через `add_droidpulse_test`.

В `cmake/Translations.cmake` описаны обновление TS и сборка QM.
В `cmake/Documentation.cmake` задана цель `docs` для сборки справочника.
Команды запускайте в `cmd.exe` из корня проекта.

## Сборка справочника

Укажите тот же пресет, что и при сборке приложения.

~~~bat
cmake --preset win64
cmake --build --preset win64 --target docs
~~~

Откройте `build/docs/html/index.html`. Для поиска символа введите имя класса
или функции в поле поиска.

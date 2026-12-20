# Подготовка выпуска DroidPulse

[О программе](../README.md) · [Сборка и тесты](DEVELOPMENT.md) · [Лицензия](../LICENSE)

## Перед упаковкой

1. Установите номер версии в [CMakeLists.txt](../CMakeLists.txt) и сверьте его с [инструкцией для пользователя](PORTABLE.md) и README. CMake передаёт версию в EXE и создаёт файл `DroidPulse.version`. Сценарий упаковки формирует `DroidPulse.files` с путями и SHA-256 файлов.
2. Выполните сборку Release и CTest. При изменениях эмулятора или журнала дополнительно пройдите проверку на отдельных телефонах AOSP и Google APIs.
3. Проверьте запуск на чистом каталоге данных и открытие ранее созданного профиля. Убедитесь, что снимки для README содержат только демонстрационные данные.

## Переносимый комплект

Закройте экземпляр DroidPulse, запущенный из `dist/DroidPulse`. При стандартной установке Qt выполните в PowerShell из корня проекта следующие команды.

```powershell
cmake --preset win64
cmake --build --preset win64
ctest --preset win64
.\scripts\package.ps1
$env:APKLAB_TEST_RELEASE_ZIP = (Resolve-Path .\dist\DroidPulse-Windows-x64.zip).Path
$env:APKLAB_TEST_RELEASE_VERSION = (Get-Content .\dist\DroidPulse\DroidPulse.version -Raw).Trim()
try {
    ctest --preset win64 -R '^updatearchive$' --output-on-failure
} finally {
    $env:APKLAB_TEST_RELEASE_ZIP = $null
    $env:APKLAB_TEST_RELEASE_VERSION = $null
}
Get-FileHash -Algorithm SHA256 -LiteralPath .\dist\DroidPulse-Windows-x64.zip
```

Для другого расположения Qt используйте [win64-env](DEVELOPMENT.md). Сценарий упаковки принимает пути из `QTDIR` и `MINGW_ROOT`. Их можно переопределить параметрами `-Qt` и `-MinGW`.

[Сценарий](../scripts/package.ps1) запускает windeployqt, добавляет библиотеки MinGW, файл LICENSE и [автономную инструкцию](PORTABLE.md) под именем README.md. Затем распаковывает ZIP во временную папку, сверяет EXE, проверяет плагины и запускает приложение с системным PATH и отдельной базой данных. При наличии тестового APK и доступных Build-Tools проверяется открытие файла.

| Результат | Назначение |
| --- | --- |
| `dist/DroidPulse/DroidPulse.exe` | Локальный запуск вместе с соседними DLL и плагинами |
| `dist/DroidPulse-Windows-x64.zip` | Архив для пользователей Windows x64 |
| `build/portable.png` | Снимок запуска распакованного EXE |

Проверьте уведомления о лицензиях Qt и MinGW в комплекте. Архив не должен содержать SDK, образы, APK, ключи, настройки или историю. После проверки удалите только временные копии упаковки этого выпуска из выведенной сценарием папки `build/package-…`. Если рабочий EXE занят, сценарий сохранит результат отдельно и сообщит путь.

## GitHub Releases

[Проверка Windows](../.github/workflows/windows.yml) собирает проект, запускает тесты и проверяет упаковку. Она не публикует релизы. Создайте тег вида `v1.2.1` на проверенном коммите и подготовьте [выпуск DroidPulse](https://github.com/RinkyTokukuru/DroidPulse/releases). Укажите SHA-256 архива и список изменений. Отметьте, что компоненты Android загружаются отдельно при первом запуске. Для перехода с APK Lab 1.2.0 нужна ручная распаковка в новую папку.

Для встроенной проверки нужен публичный стабильный выпуск, который GitHub отдаёт как [последний выпуск](https://docs.github.com/en/rest/releases/releases#get-the-latest-release). Тег `vX.Y.Z`, версия в EXE и `DroidPulse.version` должны совпадать по номеру. Прикрепите готовый `DroidPulse-Windows-x64.zip` без переименования и переупаковки. Для встроенной установки требуется поле `digest` с SHA-256 в [метаданных файла выпуска](https://docs.github.com/en/rest/releases/assets). Без него приложение предложит открыть выпуск вручную. Архивы исходного кода, автоматически создаваемые GitHub, не содержат готового EXE.

После публикации откройте [прямую ссылку из README](https://github.com/RinkyTokukuru/DroidPulse/releases/latest/download/DroidPulse-Windows-x64.zip), сравните SHA-256 и проверьте запуск после распаковки. В разделе «Настройки» → «Обновления DroidPulse» на чистом профиле должен отображаться источник `RinkyTokukuru/DroidPulse`. Нажмите «Проверить сейчас».

Для следующих выпусков проверьте встроенное обновление на отдельной копии предыдущей версии DroidPulse с тестовым каталогом `APKLAB_DATA`. Убедитесь, что появляется кнопка обновления, приложение перезапускается и тестовая история сохраняется.

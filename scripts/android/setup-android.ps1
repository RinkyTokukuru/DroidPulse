# Run setup-android.cmd. sdkmanager will ask for any required SDK licenses.
param(
    [string]$SdkManager,
    [string]$DataDir=$env:APKLAB_DATA,
    [ValidateSet('Light','Compatible')][string]$Mode='Light',
    [ValidateSet(31,33,34,35,36)][int]$ApiLevel=34,
    [switch]$IncludeFixtureTools
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$projectData=Join-Path $root 'data'
if (!$DataDir -and (Test-Path -LiteralPath $projectData -PathType Container)) {
    $DataDir=$projectData
}
if (!$DataDir) {
    $DataDir=Join-Path $env:LOCALAPPDATA 'DroidPulse\DroidPulse'
    $legacy=Join-Path $env:LOCALAPPDATA 'APK Lab\APK Lab'
    $markers=@('history.sqlite','settings.ini','avd','sdk')
    if (!($markers | Where-Object { Test-Path -LiteralPath "$DataDir\$_" }) -and
        ($markers | Where-Object { Test-Path -LiteralPath "$legacy\$_" })) {
        $DataDir=$legacy
    }
}
$sdk=Join-Path $DataDir 'sdk'
if (!$SdkManager) {
    foreach ($candidate in @($sdk,$env:ANDROID_HOME,$env:ANDROID_SDK_ROOT,"$env:LOCALAPPDATA\Android\Sdk")) {
        if ($candidate -and (Test-Path -LiteralPath "$candidate\cmdline-tools\latest\bin\sdkmanager.bat")) {
            $SdkManager="$candidate\cmdline-tools\latest\bin\sdkmanager.bat"
            break
        }
    }
}
if (!$SdkManager -or !(Test-Path -LiteralPath $SdkManager -PathType Leaf)) {
    throw 'Install Android SDK Command-line Tools from developer.android.com/studio and pass -SdkManager with the full path to sdkmanager.bat.'
}
$imageTag=if ($Mode -eq 'Compatible') { 'google_apis' } else { 'default' }
$packages=@('platform-tools','build-tools;36.0.0','emulator',"system-images;android-$ApiLevel;$imageTag;x86_64")
if ($IncludeFixtureTools) { $packages += 'platforms;android-34' }
$sdk=(New-Item -ItemType Directory -Force -Path $sdk).FullName
& $SdkManager "--sdk_root=$sdk" @packages
if ($LASTEXITCODE -ne 0) { throw 'SDK installation did not complete.' }
& "$sdk\emulator\emulator.exe" -accel-check
if ($LASTEXITCODE -ne 0) { throw 'Check the Windows Hypervisor Platform feature and CPU virtualization.' }
Write-Output "Android SDK is ready: $sdk"

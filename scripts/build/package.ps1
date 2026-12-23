param(
    [string]$Qt=$env:QTDIR,
    [string]$MinGW=$env:MINGW_ROOT
)
$ErrorActionPreference='Stop'
if ([string]::IsNullOrWhiteSpace($Qt)) { $Qt='C:\Qt\6.10.1\mingw_64' }
if ([string]::IsNullOrWhiteSpace($MinGW)) { $MinGW='C:\Qt\Tools\mingw1310_64' }
$Qt=(Resolve-Path -LiteralPath $Qt).Path
$MinGW=(Resolve-Path -LiteralPath $MinGW).Path
$root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$src=Join-Path $root 'build\win64\DroidPulse.exe'
$dist=Join-Path $root 'dist'
$stage=Join-Path $root ('private\package-'+[Guid]::NewGuid().ToString('N'))
$folder=Join-Path $stage 'DroidPulse'
$tar=Join-Path $env:SystemRoot 'System32\tar.exe'
foreach ($file in @($src,"$root\README.md","$root\LICENSE","$Qt\bin\windeployqt.exe",$tar)) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" }
}
foreach ($dir in @("$root\build","$root\private",$dist)) {
    if ((Test-Path -LiteralPath $dir) -and ((Get-Item -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected output location: $dir"
    }
}
New-Item -ItemType Directory -Force -Path $folder,$dist | Out-Null
Copy-Item -LiteralPath $src -Destination $folder
Copy-Item -LiteralPath "$root\build\win64\DroidPulse.version" -Destination $folder
Copy-Item -LiteralPath "$root\LICENSE" -Destination "$folder\LICENSE"
# Keep the user guide and its assets offline. Developer documentation stays on GitHub.
$readme=[IO.File]::ReadAllText("$root\README.md")
$readme=$readme.Replace('](docs/DEVELOPMENT.md','](https://github.com/RinkyTokukuru/DroidPulse/blob/main/docs/DEVELOPMENT.md')
[IO.File]::WriteAllText("$folder\README.md",$readme,[Text.UTF8Encoding]::new($false))
$readmeAssets=@('docs\screenshots\start.png','docs\screenshots\session.png','docs\screenshots\mark.png','resources\android-sdk-license.txt')
New-Item -ItemType Directory -Force -Path "$folder\docs\screenshots","$folder\resources" | Out-Null
foreach ($file in $readmeAssets) {
    Copy-Item -LiteralPath "$root\$file" -Destination "$folder\$file"
}
$originalPath=$env:PATH
try {
    $env:PATH="$MinGW\bin;$Qt\bin;$originalPath"
    & "$Qt\bin\windeployqt.exe" --release --no-translations --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler --compiler-runtime --exclude-plugins qpdf,qtuiotouchplugin,qicns,qtga,qtiff,qwbmp,qsqlodbc,qsqlmimer,qsqlpsql,qsqlibase,qsqloci,qsqlmysql "$folder\DroidPulse.exe"
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }
} finally {
    $env:PATH=$originalPath
}
foreach ($dll in @('libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll')) {
    Copy-Item -LiteralPath "$MinGW\bin\$dll" -Destination $folder -Force
}
Copy-Item -LiteralPath "$Qt\plugins\platforms\qoffscreen.dll" -Destination "$folder\platforms"
Copy-Item -LiteralPath "$MinGW\licenses\gcc","$MinGW\licenses\winpthreads","$MinGW\licenses\mingw-w64","$MinGW\licenses\zlib" -Destination $folder -Recurse
$qtNotices=Join-Path (Split-Path -Parent (Split-Path -Parent $Qt)) 'Licenses'
if (Test-Path -LiteralPath $qtNotices) { Copy-Item -LiteralPath $qtNotices -Destination "$folder\Qt-notices" -Recurse }
# Keep user files outside the set the updater can replace.
$manifest=Get-ChildItem -LiteralPath $folder -Recurse -File | Sort-Object FullName | ForEach-Object {
    $relative=$_.FullName.Substring($folder.Length+1).Replace('\','/')
    (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()+'  '+$relative
}
[IO.File]::WriteAllLines("$folder\DroidPulse.files",[string[]]$manifest,[Text.UTF8Encoding]::new($false))
& $tar -a -cf "$stage\DroidPulse-Windows-x64.zip" -C $stage DroidPulse
if ($LASTEXITCODE -ne 0) {throw 'Failed to create ZIP'}
$unpack=Join-Path $stage 'check'
New-Item -ItemType Directory -Path $unpack | Out-Null
& $tar -xf "$stage\DroidPulse-Windows-x64.zip" -C $unpack
if ($LASTEXITCODE -ne 0) {throw 'Failed to read ZIP'}
$cleanExe="$unpack\DroidPulse\DroidPulse.exe"
foreach ($file in @('DroidPulse.version','DroidPulse.files','README.md','LICENSE','sqldrivers\qsqlite.dll','platforms\qwindows.dll','platforms\qoffscreen.dll',
                    'Qt6Core.dll','Qt6Gui.dll','Qt6Sql.dll','Qt6Widgets.dll','Qt6Svg.dll','Qt6Network.dll',
                    'tls\qschannelbackend.dll','libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll') + $readmeAssets) {
    if (!(Test-Path -LiteralPath "$unpack\DroidPulse\$file" -PathType Leaf)) { throw "Missing ZIP member: $file" }
}
$exeHash=(Get-FileHash -LiteralPath $src).Hash
if ((Get-FileHash -LiteralPath $cleanExe).Hash -ne $exeHash) { throw 'Archived EXE mismatch' }

# Only the smoke-test child sees the isolated data path, plugins and SDK settings.
$start=[System.Diagnostics.ProcessStartInfo]::new()
$start.FileName=$cleanExe
$start.WorkingDirectory=$unpack
$start.UseShellExecute=$false
$start.CreateNoWindow=$true
$start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
$start.Arguments='--snapshot "{0}"' -f "$stage\screen.png"
$childEnv=$start.EnvironmentVariables
$childEnv['PATH']="$env:SystemRoot\System32;$env:SystemRoot"
$childEnv['QT_QPA_PLATFORM']='offscreen'
$childEnv['QT_QPA_FONTDIR']="$env:SystemRoot\Fonts"
$childEnv['APKLAB_DATA']="$stage\test-data"
$childEnv['LOCALAPPDATA']="$stage\test-data"
foreach ($name in @('QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','ANDROID_HOME','ANDROID_SDK_ROOT')) {
    $childEnv.Remove($name)
}
$apk=Join-Path $root 'private\fixture\demo.apk'
if (Test-Path -LiteralPath $apk -PathType Leaf) {
    foreach ($sdk in @($env:ANDROID_HOME,$env:ANDROID_SDK_ROOT)) {
        if ($sdk -and (Get-ChildItem -LiteralPath "$sdk\build-tools" -Directory -ErrorAction SilentlyContinue |
                       Where-Object { Test-Path -LiteralPath "$($_.FullName)\aapt2.exe" -PathType Leaf })) {
            $childEnv['ANDROID_HOME']=$sdk
            $start.Arguments+=' "{0}"' -f $apk
            break
        }
    }
}
$process=[System.Diagnostics.Process]::Start($start)
try {
    if (!$process.WaitForExit(30000) -or $process.ExitCode -ne 0 -or !(Test-Path -LiteralPath "$stage\screen.png") -or !(Test-Path -LiteralPath "$stage\test-data\history.sqlite")) {
        throw "Portable smoke test failed in $stage"
    }
} finally {
    $process.Dispose()
}
# Publish only the validated pair. Keep any previous distribution in this stage
# until the release owner has checked the result.
if ((Resolve-Path -LiteralPath $folder).Path -ne "$stage\DroidPulse" -or !$stage.StartsWith("$root\private\package-")) { throw 'Unexpected staging location' }
if ((Get-Item -LiteralPath $dist).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Unexpected dist location' }
$target=Join-Path $dist 'DroidPulse'
$archive=Join-Path $dist 'DroidPulse-Windows-x64.zip'
if (Test-Path -LiteralPath $target) {
    $old=Get-Item -LiteralPath $target
    if (Get-Process -Name DroidPulse -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$target\DroidPulse.exe" }) { throw "DroidPulse is open, tested build retained at $stage" }
    if ($old.FullName -ne "$root\dist\DroidPulse" -or ($old.Attributes -band [IO.FileAttributes]::ReparsePoint) -or !(Test-Path -LiteralPath "$target\DroidPulse.exe" -PathType Leaf)) { throw 'Unexpected output path' }
}
if (Test-Path -LiteralPath $archive) {
    $oldZip=Get-Item -LiteralPath $archive
    if ($oldZip.FullName -ne "$root\dist\DroidPulse-Windows-x64.zip" -or $oldZip.PSIsContainer -or ($oldZip.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected ZIP location' }
}
$placedFolder=$false
$placedZip=$false
try {
    if (Test-Path -LiteralPath $target) { Move-Item -LiteralPath $target -Destination "$stage\previous" }
    if (Test-Path -LiteralPath $archive) { Move-Item -LiteralPath $archive -Destination "$stage\previous.zip" }
    Move-Item -LiteralPath $folder -Destination $target
    $placedFolder=$true
    Move-Item -LiteralPath "$stage\DroidPulse-Windows-x64.zip" -Destination $archive
    $placedZip=$true
    if ((Get-FileHash -LiteralPath "$target\DroidPulse.exe").Hash -ne $exeHash) { throw 'EXE mismatch' }
} catch {
    if ($placedZip) { Move-Item -LiteralPath $archive -Destination "$stage\DroidPulse-Windows-x64.zip" }
    if ($placedFolder) { Move-Item -LiteralPath $target -Destination $folder }
    if ((Test-Path -LiteralPath "$stage\previous") -and !(Test-Path -LiteralPath $target)) {
        Move-Item -LiteralPath "$stage\previous" -Destination $target
    }
    if ((Test-Path -LiteralPath "$stage\previous.zip") -and !(Test-Path -LiteralPath $archive)) {
        Move-Item -LiteralPath "$stage\previous.zip" -Destination $archive
    }
    throw
}
Write-Output "Smoke-test screenshot $stage\screen.png"
Write-Output "Verified $target\DroidPulse.exe and $archive"
Write-Output "Temporary staging folder $stage"

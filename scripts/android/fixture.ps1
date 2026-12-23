param(
    [string]$Sdk=$env:ANDROID_HOME,
    [string]$JavaHome=$env:JAVA_HOME
)
$ErrorActionPreference='Stop'
if (!$Sdk) { $Sdk=$env:ANDROID_SDK_ROOT }
if (!$Sdk) { throw 'Set ANDROID_HOME or pass -Sdk with the Android SDK path.' }
if (!$JavaHome) { throw 'Set JAVA_HOME or pass -JavaHome with the JDK 17 path.' }
$root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$src=Join-Path $root 'tests\fixture'
$out=Join-Path $root 'private\fixture'
$bt=Join-Path $Sdk 'build-tools\36.0.0'
$androidJar=Join-Path $Sdk 'platforms\android-34\android.jar'
foreach ($tool in @('java','javac','jar','keytool')) {
    if (!(Test-Path -LiteralPath "$JavaHome\bin\$tool.exe" -PathType Leaf)) {
        throw "Missing $tool.exe. Point -JavaHome or JAVA_HOME at a full JDK 17 installation."
    }
}
foreach ($tool in @($androidJar,"$bt\aapt2.exe","$bt\zipalign.exe","$bt\lib\d8.jar","$bt\lib\apksigner.jar")) {
    if (!(Test-Path -LiteralPath $tool -PathType Leaf)) {
        throw "Missing $tool. Install Android Platform 34 and Build-Tools 36.0.0 in the SDK selected by -Sdk or ANDROID_HOME."
    }
}
New-Item -ItemType Directory -Force -Path "$out\classes" | Out-Null
function Invoke-FixtureTool {
    $exe,$params=$args
    & $exe @params
    if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" }
}
Invoke-FixtureTool "$bt\aapt2.exe" link -I $androidJar --manifest "$src\AndroidManifest.xml" -o "$out\base.apk"
Invoke-FixtureTool "$JavaHome\bin\javac.exe" -encoding UTF-8 --release 8 -classpath $androidJar -d "$out\classes" "$src\MainActivity.java"
Invoke-FixtureTool "$JavaHome\bin\java.exe" -cp "$bt\lib\d8.jar" com.android.tools.r8.D8 --min-api 24 --lib $androidJar --output $out "$out\classes\dev\apklab\fixture\MainActivity.class"
Invoke-FixtureTool "$JavaHome\bin\jar.exe" uf "$out\base.apk" -C $out classes.dex
Invoke-FixtureTool "$bt\zipalign.exe" -f 4 "$out\base.apk" "$out\aligned.apk"
$key="$out\demo.keystore"
if (!(Test-Path -LiteralPath $key)) {
    Invoke-FixtureTool "$JavaHome\bin\keytool.exe" -genkeypair -keystore $key -storepass labtest -keypass labtest -alias demo -keyalg RSA -keysize 2048 -validity 3650 -dname 'CN=Local DroidPulse fixture'
}
Invoke-FixtureTool "$JavaHome\bin\java.exe" -jar "$bt\lib\apksigner.jar" sign --ks $key --ks-pass pass:labtest --out "$out\demo.apk" "$out\aligned.apk"
Invoke-FixtureTool "$bt\aapt2.exe" dump badging "$out\demo.apk"

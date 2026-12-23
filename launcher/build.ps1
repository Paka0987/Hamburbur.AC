param(
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$Ndk = $env:ANDROID_NDK_HOME,
    [string]$Key = (Join-Path $PSScriptRoot 'launcher.jks'),
    [string]$KeyPassword = 'hamburbur',
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build')
)

$ErrorActionPreference = 'Stop'

function Invoke-Tool([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $Program -Leaf) failed" }
}

if (-not $Sdk -and $env:LOCALAPPDATA) { $Sdk = Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
if (-not $Sdk -or -not (Test-Path $Sdk)) { throw 'The Android SDK was not found. Set ANDROID_HOME or pass -Sdk with its folder.' }
if (-not $Ndk) { $Ndk = (Get-ChildItem (Join-Path $Sdk 'ndk') -Directory -Filter '27.*' | Sort-Object Name | Select-Object -Last 1).FullName }
$tools = (Get-ChildItem (Join-Path $Sdk 'build-tools') -Directory | Sort-Object { [version]($_.Name -replace '-.*') } | Select-Object -Last 1).FullName
$android = Join-Path (Get-ChildItem (Join-Path $Sdk 'platforms') -Directory | Sort-Object { [int]($_.Name -replace '\D') } | Select-Object -Last 1).FullName 'android.jar'
$javac = (Get-Command javac).Source
$java = Join-Path (Split-Path $javac) 'java.exe'
$keytool = Join-Path (Split-Path $javac) 'keytool.exe'

if (Test-Path $BuildDir) { Remove-Item $BuildDir -Recurse -Force }
$assets = Join-Path $BuildDir 'assets'
$classes = Join-Path $BuildDir 'classes'
$generated = Join-Path $BuildDir 'generated'
New-Item -ItemType Directory -Force $classes, $generated | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'assets') $assets -Recurse

$clang = Join-Path $Ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
Invoke-Tool $clang @('--target=aarch64-linux-android29', '-std=c++20', '-O2', '-Wall', '-Wextra', '-fno-exceptions', '-fno-rtti', '-fvisibility=hidden', '-shared', '-fPIC', '-static-libstdc++', '-s', '-Wl,-soname,libmain.so', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined', '-Wl,--exclude-libs,ALL', '-Wl,--gc-sections', '-ffunction-sections', (Join-Path $PSScriptRoot 'loader\Loader.cpp'), '-llog', '-o', (Join-Path $assets 'libmain.so'))

$resources = Join-Path $BuildDir 'resources.zip'
$base = Join-Path $BuildDir 'base.apk'
Invoke-Tool (Join-Path $tools 'aapt2.exe') @('compile', '--dir', (Join-Path $PSScriptRoot 'res'), '-o', $resources)
Invoke-Tool (Join-Path $tools 'aapt2.exe') @('link', '-I', $android, '--manifest', (Join-Path $PSScriptRoot 'AndroidManifest.xml'), '-A', $assets, '--java', $generated, '--min-sdk-version', '29', '--target-sdk-version', '34', '--version-code', '2', '--version-name', '1.1', '-o', $base, $resources)

$sources = @(Get-ChildItem (Join-Path $PSScriptRoot 'src'), $generated -Recurse -Filter '*.java' | ForEach-Object { $_.FullName })
Invoke-Tool $javac (@('-encoding', 'UTF-8', '-source', '11', '-target', '11', '-Xlint:-options', '-classpath', $android, '-d', $classes) + $sources)
$compiled = @(Get-ChildItem $classes -Recurse -Filter '*.class' | ForEach-Object { $_.FullName })
Invoke-Tool $java (@('-cp', (Join-Path $tools 'lib\d8.jar'), 'com.android.tools.r8.D8', '--release', '--min-api', '29', '--lib', $android, '--output', $BuildDir) + $compiled)

Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::Open($base, 'Update')
[System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $BuildDir 'classes.dex'), 'classes.dex') | Out-Null
$zip.Dispose()

if (-not (Test-Path $Key)) {
    New-Item -ItemType Directory -Force (Split-Path $Key) | Out-Null
    $ErrorActionPreference = 'Continue'
    & $keytool -genkeypair -keystore $Key -storepass $KeyPassword -alias launcher -keyalg RSA -keysize 2048 -validity 20000 -dname 'CN=Hamburbur.AC' 2>$null
    $ErrorActionPreference = 'Stop'
    if (-not (Test-Path $Key)) { throw 'Could not make the signing key.' }
}
$aligned = Join-Path $BuildDir 'aligned.apk'
$result = Join-Path $PSScriptRoot 'HamburburLauncher.apk'
Invoke-Tool (Join-Path $tools 'zipalign.exe') @('-f', '4', $base, $aligned)
Invoke-Tool $java @('-jar', (Join-Path $tools 'lib\apksigner.jar'), 'sign', '--ks', $Key, '--ks-pass', "pass:$KeyPassword", '--v4-signing-enabled', 'false', '--out', $result, $aligned)
Write-Host "Built $result"

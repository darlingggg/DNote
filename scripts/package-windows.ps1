param(
    [Parameter(Mandatory = $true)]
    [string]$QtPrefix,

    [string]$BuildDir = "build-win-release",
    [string]$DistDir = "dist",
    [string]$Generator = "Visual Studio 17 2022",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

function Invoke-Native {
    param(
        [Parameter(Mandatory = $true)]
        [string]$FilePath,
        [Parameter(Mandatory = $true)]
        [string[]]$Arguments
    )
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed with exit code ${LASTEXITCODE}: $FilePath $($Arguments -join ' ')"
    }
}

$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$qtPrefixFull = (Resolve-Path $QtPrefix).Path
$windeployqt = Join-Path $qtPrefixFull "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) {
    throw "windeployqt.exe not found: $windeployqt"
}

$cmakeLists = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
$match = [regex]::Match($cmakeLists, "project\(\s*DNote\s+VERSION\s+([0-9][0-9.]*)")
if (-not $match.Success) {
    throw "Failed to parse DNote version from CMakeLists.txt"
}
$version = $match.Groups[1].Value

$buildPath = if ([System.IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir
} else {
    Join-Path $root $BuildDir
}
$distPath = if ([System.IO.Path]::IsPathRooted($DistDir)) {
    $DistDir
} else {
    Join-Path $root $DistDir
}
$packageName = "DNote-$version-windows-x64"
$packageDir = Join-Path $distPath $packageName
$zipPath = Join-Path $distPath "$packageName.zip"

$configureArgs = @(
    "-S", $root,
    "-B", $buildPath,
    "-G", $Generator,
    "-DCMAKE_BUILD_TYPE=Release",
    "-DDNOTE_WEB_UI=ON",
    "-DCMAKE_PREFIX_PATH=$qtPrefixFull"
)
if ($Generator -like "Visual Studio *") {
    $configureArgs += @("-A", "x64")
}
Invoke-Native "cmake" $configureArgs
Invoke-Native "cmake" @("--build", $buildPath, "--config", "Release", "--parallel")

$env:PATH = (Join-Path $qtPrefixFull "bin") + ";" + $env:PATH
$exeCandidates = @(
    (Join-Path $buildPath "Release\DNote.exe"),
    (Join-Path $buildPath "DNote.exe")
)
$builtExe = $exeCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $builtExe) {
    throw "DNote.exe not found under $buildPath"
}

if (-not $SkipTests) {
    Invoke-Native "ctest" @("--test-dir", $buildPath, "-C", "Release", "--output-on-failure")
}

$savedQpa = $env:QT_QPA_PLATFORM
try {
    $env:QT_QPA_PLATFORM = "offscreen"
    $smoke = (& $builtExe --smoke-test 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $smoke -notmatch "SMOKE OK") {
        throw "Build smoke test failed: $smoke"
    }
    Write-Host $smoke
} finally {
    $env:QT_QPA_PLATFORM = $savedQpa
}

if (-not (Test-Path $distPath)) {
    New-Item -ItemType Directory -Path $distPath -Force | Out-Null
}
if (Test-Path $packageDir) {
    Remove-Item $packageDir -Recurse -Force
}
New-Item -ItemType Directory -Path $packageDir -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $packageDir "docs") -Force | Out-Null

$targetExe = Join-Path $packageDir "DNote.exe"
Copy-Item $builtExe $targetExe
Copy-Item (Join-Path $root "README.md") (Join-Path $packageDir "README.md")
Copy-Item (Join-Path $root "docs\README.md") (Join-Path $packageDir "docs\README.md")
Copy-Item (Join-Path $root "docs\licenses") (Join-Path $packageDir "docs\licenses") -Recurse

# Deploy the app-local CRT below. Extracting a ZIP would never run vc_redist.
$deployArgs = @("--release", "--no-system-d3d-compiler", "--no-compiler-runtime")
$deployHelp = & $windeployqt --help | Out-String
if ($deployHelp.Contains("--no-system-dxc-compiler")) {
    $deployArgs += "--no-system-dxc-compiler"
}
if ($deployHelp.Contains("--skip-plugin-types")) {
    $deployArgs += @("--skip-plugin-types", "position,qmltooling")
}
$deployArgs += $targetExe
Invoke-Native $windeployqt $deployArgs

$vcRoot = $env:VCINSTALLDIR
if (-not $vcRoot) {
    $vswhere = Join-Path ([Environment]::GetFolderPath("ProgramFilesX86")) "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
            Select-Object -First 1
        if ($vsPath) { $vcRoot = Join-Path $vsPath "VC" }
    }
}
if (-not $vcRoot) { throw "Cannot locate MSVC. Run from the VS 2022 x64 developer shell." }
$crt = Get-ChildItem -LiteralPath (Join-Path $vcRoot "Redist\MSVC") -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC143.CRT" } |
    Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $crt) { throw "MSVC 2022 x64 redistributable DLLs missing under $vcRoot." }
Get-ChildItem -LiteralPath $crt -Filter "*.dll" -File | Copy-Item -Destination $packageDir

# Qt may copy all Chromium locales even when --translations is specified.
$locales = Join-Path $packageDir "translations\qtwebengine_locales"
Get-ChildItem -LiteralPath $locales -File -Filter "*.pak" |
    Where-Object { $_.BaseName -notin @("en-US", "en-GB", "zh-CN", "zh-TW") } |
    Remove-Item
Get-ChildItem -LiteralPath (Join-Path $packageDir "translations") -File -Filter "qt_*.qm" |
    Where-Object { $_.BaseName -notin @("qt_en", "qt_zh_CN", "qt_zh_TW") } |
    Remove-Item
Get-ChildItem -LiteralPath (Join-Path $packageDir "sqldrivers") -File -Filter "*.dll" |
    Where-Object { $_.Name -ne "qsqlite.dll" } | Remove-Item
# The embedded offline pages do not expose Chromium DevTools.
$devtools = Join-Path $packageDir "resources\qtwebengine_devtools_resources.pak"
if (Test-Path -LiteralPath $devtools) { Remove-Item -LiteralPath $devtools }

# Keep the offscreen platform plugin available for headless smoke checks and
# make plugin lookup deterministic regardless of the caller's environment.
$offscreenSource = Join-Path $qtPrefixFull "plugins\platforms\qoffscreen.dll"
$platformDir = Join-Path $packageDir "platforms"
if (Test-Path $offscreenSource) {
    New-Item -ItemType Directory -Path $platformDir -Force | Out-Null
    Copy-Item $offscreenSource (Join-Path $platformDir "qoffscreen.dll")
}
@"
[Paths]
Prefix = .
Plugins = .
"@ | Set-Content -Encoding ASCII (Join-Path $packageDir "qt.conf")

$requiredFiles = @(
    $targetExe,
    (Join-Path $packageDir "msvcp140.dll"),
    (Join-Path $packageDir "vcruntime140.dll"),
    (Join-Path $packageDir "vcruntime140_1.dll"),
    (Join-Path $locales "en-US.pak"),
    (Join-Path $locales "zh-CN.pak"),
    (Join-Path $packageDir "platforms\qwindows.dll"),
    (Join-Path $packageDir "imageformats\qwebp.dll"),
    (Join-Path $packageDir "Qt6WebEngineWidgets.dll"),
    (Join-Path $packageDir "Qt6WebEngineCore.dll"),
    (Join-Path $packageDir "Qt6WebChannel.dll"),
    (Join-Path $packageDir "QtWebEngineProcess.exe"),
    (Join-Path $packageDir "resources\qtwebengine_resources.pak"),
    (Join-Path $packageDir "resources\icudtl.dat"),
    (Join-Path $packageDir "sqldrivers\qsqlite.dll")
)
foreach ($required in $requiredFiles) {
    if (-not (Test-Path $required)) {
        throw "Deployed package is missing required file: $required"
    }
}

# Verify the deployed copy runs with no Qt installation on PATH.
$savedPath = $env:PATH
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = "offscreen"
    $packageSmoke = (& $targetExe --smoke-test 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $packageSmoke -notmatch "SMOKE OK") {
        throw "Packaged smoke test failed: $packageSmoke"
    }
    Write-Host $packageSmoke
} finally {
    $env:PATH = $savedPath
    $env:QT_QPA_PLATFORM = $savedQpa
}

Compress-Archive -Path $packageDir -DestinationPath $zipPath -Force

Write-Host "Package directory: $packageDir"
Write-Host "Package archive:   $zipPath"

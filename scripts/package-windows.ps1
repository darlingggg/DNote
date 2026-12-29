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

$deployArgs = @(
    "--release",
    "--no-system-d3d-compiler",
    "--compiler-runtime",
    $targetExe
)

# windeployqt --compiler-runtime needs VCINSTALLDIR to locate the CRT; derive
# it from vswhere when the script was not started from a VS developer shell.
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vswhere) {
    $vsPath = (& $vswhere -latest -products * -property installationPath |
        Select-Object -First 1)
    if ($vsPath) {
        $vsPath = $vsPath.Trim()
    }
}
$savedVcInstallDir = $env:VCINSTALLDIR
try {
    if (-not $env:VCINSTALLDIR -and $vsPath) {
        $env:VCINSTALLDIR = Join-Path $vsPath "VC\"
    }
    Invoke-Native $windeployqt $deployArgs
} finally {
    $env:VCINSTALLDIR = $savedVcInstallDir
}

# Fall back to copying the MSVC CRT directly when windeployqt could not find
# it (for example, when vswhere is unavailable).
$needsRuntime = -not (Test-Path (Join-Path $packageDir "vcruntime140.dll"))
if ($needsRuntime -and $vsPath) {
    $redistRoot = Join-Path $vsPath "VC\Redist\MSVC"
    if (Test-Path $redistRoot) {
        $crtSource = Get-ChildItem $redistRoot -Directory |
            Where-Object {
                Test-Path (Join-Path $_.FullName "x64\Microsoft.VC143.CRT")
            } |
            Sort-Object Name -Descending |
            Select-Object -First 1
        if ($crtSource) {
            $crtDir = Join-Path $crtSource.FullName "x64\Microsoft.VC143.CRT"
            Get-ChildItem $crtDir -Filter "*.dll" |
                Copy-Item -Destination $packageDir -Force
        }
    }
}
if (-not (Test-Path (Join-Path $packageDir "vcruntime140.dll"))) {
    Write-Warning "MSVC runtime DLLs were not found; the target machine needs the Visual C++ Redistributable."
}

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

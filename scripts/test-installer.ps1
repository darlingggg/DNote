param(
    [Parameter(Mandatory = $true)]
    [string]$PackageDir
)

$ErrorActionPreference = "Stop"
$package = Get-Item -LiteralPath $PackageDir
$setup = Get-Item -LiteralPath ($package.FullName + "-setup.exe")
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ("DNote-test-" + [guid]::NewGuid().ToString("N"))
$install = Join-Path $testRoot "Program"
$env:LOCALAPPDATA = Join-Path $testRoot "Local"
$env:APPDATA = Join-Path $testRoot "Roaming"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_QPA_PLATFORM = "offscreen"

function Invoke-SetupCheck([string]$File, [string[]]$Options) {
    $process = Start-Process -FilePath $File -ArgumentList $Options -WindowStyle Hidden -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "$File exited with $($process.ExitCode)" }
}

Invoke-SetupCheck $setup.FullName @("/S", "/NoIntegration", "/D=$install")
$installed = Get-ChildItem -LiteralPath $install -File -Recurse
$total = ($installed | Measure-Object -Property Length -Sum).Sum
Write-Host "Installer bytes: $($setup.Length), installed bytes: $total"
foreach ($file in Get-ChildItem -LiteralPath $package.FullName -Recurse -File) {
    $copy = Join-Path $install $file.FullName.Substring($package.FullName.Length + 1)
    if ((Get-FileHash -LiteralPath $copy).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
        throw "Installer payload mismatch: $copy"
    }
}

$smoke = (& (Join-Path $install "DNote.exe") --smoke-test 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $smoke -notmatch "SMOKE OK") { throw "Smoke failed: $smoke" }
Write-Host "SMOKE OK"

$sentinel = Join-Path $install "keep.txt"
Set-Content -LiteralPath $sentinel -Value "unrelated"
Invoke-SetupCheck (Join-Path $install "Uninstall.exe") @("/S")
if ((Get-Content -LiteralPath $sentinel) -ne "unrelated") { throw "Unrelated file was changed" }
foreach ($file in $installed) {
    if (Test-Path -LiteralPath $file.FullName) { throw "File left after uninstall: $($file.FullName)" }
}
Remove-Item -LiteralPath $sentinel
Write-Host "UNINSTALL OK"

param(
    [Parameter(Mandatory = $true)]
    [string]$PackageDir,
    [string]$MakeNsis = "makensis.exe"
)

$ErrorActionPreference = "Stop"
$package = Get-Item -LiteralPath $PackageDir
if ($package.Name -notmatch '^DNote-(\d+\.\d+\.\d+)-windows-x64$') {
    throw "Expected a DNote-<version>-windows-x64 portable directory."
}
$version = $Matches[1]
$compiler = (Get-Command $MakeNsis -CommandType Application -ErrorAction Stop).Source
$output = Join-Path $package.Parent.FullName ($package.Name + "-setup.exe")
foreach ($file in @("DNote.exe", "QtWebEngineProcess.exe", "qt.conf", "sqldrivers\qsqlite.dll")) {
    if (-not (Test-Path -LiteralPath (Join-Path $package.FullName $file) -PathType Leaf)) {
        throw "Incomplete portable directory: missing $file"
    }
}

# Only remove known files and empty application directories on uninstall.
$items = Get-ChildItem -LiteralPath $package.FullName -Force -Recurse
$files = $items | Where-Object { -not $_.PSIsContainer }
$directories = $items | Where-Object { $_.PSIsContainer } | Sort-Object FullName -Descending
$sizeKB = [math]::Ceiling(($files | Measure-Object -Property Length -Sum).Sum / 1KB)
$commands = foreach ($item in @($files) + @($directories)) {
    $relative = $item.FullName.Substring($package.FullName.Length + 1).Replace('$', '$$')
    $action = if ($item.PSIsContainer) { 'RMDir' } else { 'Delete' }
    '{0} "$INSTDIR\{1}"' -f $action, $relative
}

$cleanup = [IO.Path]::GetTempFileName()
try {
    [IO.File]::WriteAllLines($cleanup, [string[]]$commands, [Text.UTF8Encoding]::new($true))
    $source = Join-Path $PSScriptRoot "windows-installer.nsi"
    & $compiler /V2 "/DVERSION=$version" "/DPACKAGE=$($package.FullName)" "/DOUTPUT=$output" "/DCLEANUP=$cleanup" "/DSIZE_KB=$sizeKB" $source
    if ($LASTEXITCODE -ne 0) { throw "makensis failed: $LASTEXITCODE" }
    Get-Item -LiteralPath $output | Select-Object FullName, Length
} finally {
    Remove-Item -LiteralPath $cleanup -Force
}

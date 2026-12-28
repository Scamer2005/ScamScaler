<#
.SYNOPSIS
    Schneller Debug-Build für lokale Entwicklung und Tests unter Windows 11.
#>
[CmdletBinding()]
param(
    [string]$QtDir = "",
    [switch]$Run
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build\debug"

$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -and (Test-Path $vsWhere)) {
    $vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    $vsDevCmd = if ($vsPath) { Join-Path $vsPath "Common7\Tools\VsDevCmd.bat" } else { "" }
    if ($vsDevCmd -and (Test-Path $vsDevCmd)) {
        $envLines = cmd /c "`"$vsDevCmd`" -arch=x64 -host_arch=x64 -no_logo && set"
        foreach ($line in $envLines) {
            if ($line -match '^([^=]+)=(.*)$') {
                [System.Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], "Process")
            }
        }
    }
}

$resolvedQt = $QtDir
if (-not $resolvedQt -and (Test-Path "C:\Qt")) {
    $found = Get-ChildItem "C:\Qt" -Directory -Filter "6.*" | Sort-Object Name -Descending |
        ForEach-Object { Get-ChildItem $_.FullName -Directory -Filter "msvc*_64" -ErrorAction SilentlyContinue } |
        Select-Object -First 1
    if ($found) { $resolvedQt = $found.FullName }
}
if (-not $resolvedQt) {
    throw "Qt 6 (MSVC x64) nicht gefunden. Bitte -QtDir <Pfad> übergeben."
}

& cmake -S $Root -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$resolvedQt" -DSCAMSCALER_BUILD_TESTS=ON
if ($LASTEXITCODE -ne 0) { throw "CMake Debug Configure fehlgeschlagen." }

& cmake --build $BuildDir --config Debug --parallel
if ($LASTEXITCODE -ne 0) { throw "Debug Build fehlgeschlagen." }

& ctest --test-dir $BuildDir --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "ctest fehlgeschlagen." }

$exe = Join-Path $BuildDir "bin\ScamScaler.exe"
$windeployqt = Join-Path $resolvedQt "bin\windeployqt.exe"
& $windeployqt --debug --qmldir (Join-Path $Root "qml") $exe
if ($LASTEXITCODE -ne 0) { throw "windeployqt --debug fehlgeschlagen." }

Write-Host "Debug Build bereit: $exe" -ForegroundColor Green
if ($Run) {
    Start-Process $exe
}

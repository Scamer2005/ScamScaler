<#
.SYNOPSIS
    Vollautomatischer Windows-11-Release-Build und MSI-Packager für ScamScaler.
.DESCRIPTION
    Prüft alle Build-Voraussetzungen, kompiliert das eigenständige native C++20/Qt-6-Programm
    für x64 Release, führt ctest aus, deployt alle Qt/QML/Runtime-DLLs mit windeployqt,
    generiert dynamisch das WiX-v4-Dateimanifest (Harvest.wxs), erstellt
    dist/ScamScaler-Setup-<VERSION>-x64.msi inkl. SHA256SUMS.txt und validiert das MSI
    über Windows Installer COM.
.PARAMETER QtDir
    Optionaler Pfad zur Qt-6-MSVC-x64-Installation (z. B. C:\Qt\6.7.2\msvc2019_64).
.PARAMETER BuildBootstrapper
    Erstellt zusätzlich den WiX-Burn-Bootstrapper (Bundle.wxs), falls prereq\vc_redist.x64.exe vorhanden ist.
.PARAMETER InstallTest
    Führt nach erfolgreicher MSI-Erstellung eine stille Installations- und Startprüfung (Admin) aus.
.PARAMETER Clean
    Löscht build\release und dist\deploy vor dem Build.
.PARAMETER UseVcpkg
    Aktiviert die vcpkg-Toolchain (erfordert builtin-baseline in vcpkg.json).
#>
[CmdletBinding()]
param(
    [string]$QtDir = "",
    [switch]$BuildBootstrapper,
    [switch]$InstallTest,
    [switch]$Clean,
    [switch]$UseVcpkg
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
$VersionFile = Join-Path $Root "VERSION.txt"
if (-not (Test-Path $VersionFile)) {
    throw "VERSION.txt-Datei fehlt: $VersionFile"
}
$Version = (Get-Content $VersionFile -Raw).Trim()
if ($Version -notmatch '^\d+\.\d+\.\d+$') {
    throw "Ungültige Versionsnummer in VERSION.txt: '$Version' (erwartet: X.Y.Z)"
}

$BuildDir = Join-Path $Root "build\release"
$DeployDir = Join-Path $Root "dist\deploy\ScamScaler"
$DistDir = Join-Path $Root "dist"
$MsiName = "ScamScaler-Setup-$Version-x64.msi"
$MsiPath = Join-Path $DistDir $MsiName
$HarvestWxs = Join-Path $BuildDir "Harvest.wxs"
$ExpectedUpgradeCode = "{7C5A8F1E-42B9-4D8B-9E3A-6A12F5E8C104}"

function Write-Step([int]$Num, [int]$Total, [string]$Text) {
    Write-Host ""
    Write-Host "[$Num/$Total] $Text" -ForegroundColor Cyan
}

function Fail([string]$Message, [string]$Hint = "") {
    Write-Host ""
    Write-Host "FEHLER: $Message" -ForegroundColor Red
    if ($Hint) {
        Write-Host "Installation / Lösung: $Hint" -ForegroundColor Yellow
    }
    exit 1
}

function Import-VsDevEnvironment {
    $vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vsWhere)) {
        return $false
    }
    $vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    if (-not $vsPath) {
        return $false
    }
    $vsDevCmd = Join-Path $vsPath "Common7\Tools\VsDevCmd.bat"
    if (-not (Test-Path $vsDevCmd)) {
        return $false
    }
    Write-Host "Lade MSVC x64 Build-Umgebung aus: $vsPath" -ForegroundColor DarkGray
    $envLines = cmd /c "`"$vsDevCmd`" -arch=x64 -host_arch=x64 -no_logo && set"
    foreach ($line in $envLines) {
        if ($line -match '^([^=]+)=(.*)$') {
            [System.Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], "Process")
        }
    }
    return $true
}

function Resolve-Qt6Directory([string]$Explicit) {
    $candidates = @()
    if ($Explicit) { $candidates += $Explicit }
    if ($env:Qt6_DIR) {
        $candidates += (Split-Path (Split-Path (Split-Path $env:Qt6_DIR -Parent) -Parent) -Parent)
    }
    if ($env:QTDIR) { $candidates += $env:QTDIR }
    if (Test-Path "C:\Qt") {
        Get-ChildItem "C:\Qt" -Directory -Filter "6.*" -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object {
                Get-ChildItem $_.FullName -Directory -Filter "msvc*_64" -ErrorAction SilentlyContinue |
                    ForEach-Object { $candidates += $_.FullName }
            }
    }
    foreach ($c in $candidates) {
        if (-not $c) { continue }
        $qtCfg = Join-Path $c "lib\cmake\Qt6\Qt6Config.cmake"
        $deployExe = Join-Path $c "bin\windeployqt.exe"
        if ((Test-Path $qtCfg) -and (Test-Path $deployExe)) {
            return (Resolve-Path $c).Path
        }
    }
    return $null
}

function New-DeterministicGuid([string]$Seed) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $bytes = $sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes("ScamScaler-WiX:$Seed"))
    $sha.Dispose()
    $guidBytes = New-Object byte[] 16
    [Array]::Copy($bytes, 0, $guidBytes, 0, 16)
    $guidBytes[6] = ($guidBytes[6] -band 0x0F) -bor 0x50
    $guidBytes[8] = ($guidBytes[8] -band 0x3F) -bor 0x80
    return ([Guid]::new($guidBytes)).ToString("B").ToUpperInvariant()
}

function New-HarvestWxs([string]$SourceDir, [string]$OutPath) {
    $excludedRelPaths = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    @(
        "ScamScaler.exe",
        "THIRD_PARTY_NOTICES.md",
        "LICENSE_AND_COMPLIANCE.md",
        "shaders\color_grade.hlsl",
        "shaders\color_grade.comp"
    ) | ForEach-Object { [void]$excludedRelPaths.Add($_) }

    $files = Get-ChildItem -Path $SourceDir -Recurse -File | Sort-Object FullName
    $dirIdMap = @{}
    $dirChildren = @{}
    $dirFiles = @{}
    $dirIdMap[""] = "INSTALLFOLDER"
    $script:dirCounter = 0
    $fileCounter = 0

    function Ensure-DirNode([string]$RelDir) {
        if ($dirIdMap.ContainsKey($RelDir)) { return $dirIdMap[$RelDir] }
        $parent = Split-Path $RelDir -Parent
        if ($null -eq $parent) { $parent = "" }
        [void](Ensure-DirNode $parent)
        $script:dirCounter++
        $id = "Dir_$($script:dirCounter)"
        $dirIdMap[$RelDir] = $id
        if (-not $dirChildren.ContainsKey($parent)) { $dirChildren[$parent] = New-Object System.Collections.Generic.List[string] }
        $dirChildren[$parent].Add($RelDir)
        return $id
    }

    foreach ($f in $files) {
        $rel = $f.FullName.Substring($SourceDir.Length).TrimStart('\')
        if ($excludedRelPaths.Contains($rel)) { continue }
        $relDir = Split-Path $rel -Parent
        if ($null -eq $relDir) { $relDir = "" }
        [void](Ensure-DirNode $relDir)
        if (-not $dirFiles.ContainsKey($relDir)) { $dirFiles[$relDir] = New-Object System.Collections.Generic.List[object] }
        $dirFiles[$relDir].Add([PSCustomObject]@{ Rel = $rel; Full = $f.FullName; Name = $f.Name })
    }

    $xml = New-Object System.Text.StringBuilder
    [void]$xml.AppendLine('<?xml version="1.0" encoding="utf-8"?>')
    [void]$xml.AppendLine('<Wix xmlns="http://wixtoolset.org/schemas/v4/wxs">')
    [void]$xml.AppendLine('  <Fragment>')

    function Write-DirFragment([string]$RelDir, [int]$Indent) {
        if (-not $dirChildren.ContainsKey($RelDir)) { return }
        $pad = " " * $Indent
        foreach ($childRel in $dirChildren[$RelDir]) {
            $id = $dirIdMap[$childRel]
            $leafEsc = [System.Security.SecurityElement]::Escape((Split-Path $childRel -Leaf))
            [void]$xml.AppendLine("$pad<Directory Id=`"$id`" Name=`"$leafEsc`">")
            Write-DirFragment $childRel ($Indent + 2)
            [void]$xml.AppendLine("$pad</Directory>")
        }
    }

    if ($dirChildren.ContainsKey("")) {
        [void]$xml.AppendLine('    <DirectoryRef Id="INSTALLFOLDER">')
        Write-DirFragment "" 6
        [void]$xml.AppendLine('    </DirectoryRef>')
    }

    [void]$xml.AppendLine('  </Fragment>')
    [void]$xml.AppendLine('  <Fragment>')
    [void]$xml.AppendLine('    <ComponentGroup Id="DeployedRuntimeFiles">')

    foreach ($relDir in ($dirFiles.Keys | Sort-Object)) {
        $targetDirId = $dirIdMap[$relDir]
        foreach ($item in $dirFiles[$relDir]) {
            $fileCounter++
            $compId = "RtComp_$fileCounter"
            $fileId = "RtFile_$fileCounter"
            $guid = New-DeterministicGuid $item.Rel
            $srcEsc = [System.Security.SecurityElement]::Escape($item.Full)
            [void]$xml.AppendLine("      <Component Id=`"$compId`" Directory=`"$targetDirId`" Guid=`"$guid`">")
            [void]$xml.AppendLine("        <File Id=`"$fileId`" Source=`"$srcEsc`" KeyPath=`"yes`" />")
            [void]$xml.AppendLine("      </Component>")
        }
    }

    [void]$xml.AppendLine('    </ComponentGroup>')
    [void]$xml.AppendLine('  </Fragment>')
    [void]$xml.AppendLine('</Wix>')
    [System.IO.File]::WriteAllText($OutPath, $xml.ToString(), [System.Text.Encoding]::UTF8)
    return $fileCounter
}

function Verify-MsiPackage([string]$PathToMsi, [string]$ExpectedVer, [string]$ExpectedUpgrade) {
    if (-not (Test-Path $PathToMsi)) {
        Fail "MSI wurde nicht erzeugt: $PathToMsi"
    }
    $item = Get-Item $PathToMsi
    if ($item.Length -le 0) {
        Fail "MSI hat eine Dateigröße von 0 Bytes: $PathToMsi"
    }

    $installer = New-Object -ComObject WindowsInstaller.Installer
    $db = $null
    try {
        # msiOpenDatabaseModeReadOnly = 0
        $db = $installer.OpenDatabase($item.FullName, 0)

        function Get-MsiProp([string]$Name) {
            $sql = 'SELECT `Value` FROM `Property` WHERE `Property` = ''' + $Name + ''''
            $view = $db.OpenView($sql)
            [void]$view.Execute()
            $rec = $view.Fetch()
            $val = if ($rec) { [string]$rec.StringData(1) } else { "" }
            [void]$view.Close()
            return $val.Trim()
        }

        $prodName = Get-MsiProp "ProductName"
        $prodVer = Get-MsiProp "ProductVersion"
        $upgrade = Get-MsiProp "UpgradeCode"

        if ($prodName -ne "ScamScaler") {
            Fail "MSI ProductName stimmt nicht: erwartet 'ScamScaler', gefunden '$prodName'"
        }
        if ($prodVer -ne $ExpectedVer) {
            Fail "MSI ProductVersion stimmt nicht: erwartet '$ExpectedVer', gefunden '$prodVer'"
        }
        if ($upgrade.ToUpperInvariant() -ne $ExpectedUpgrade.ToUpperInvariant()) {
            Fail "MSI UpgradeCode stimmt nicht: erwartet '$ExpectedUpgrade', gefunden '$upgrade'"
        }

        $fileView = $db.OpenView('SELECT `FileName` FROM `File`')
        [void]$fileView.Execute()
        $fileNames = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
        $totalFiles = 0
        while ($null -ne ($rec = $fileView.Fetch())) {
            $totalFiles++
            $rawName = $rec.StringData(1)
            $longName = if ($rawName.Contains('|')) { $rawName.Split('|')[-1] } else { $rawName }
            [void]$fileNames.Add($longName)
        }
        [void]$fileView.Close()

        foreach ($required in @("ScamScaler.exe", "Qt6Core.dll", "qwindows.dll", "color_grade.hlsl", "THIRD_PARTY_NOTICES.md")) {
            if (-not $fileNames.Contains($required)) {
                Fail "Pflichtdatei fehlt im MSI: $required" "Prüfe die windeployqt-Ausgabe in $DeployDir."
            }
        }

        $sizeMb = [Math]::Round($item.Length / 1MB, 2)
        Write-Host "MSI-Verifikation bestanden: $prodName v$prodVer | $totalFiles Dateien | $sizeMb MB" -ForegroundColor Green
    } finally {
        if ($db) { [void][System.Runtime.InteropServices.Marshal]::ReleaseComObject($db) }
        [void][System.Runtime.InteropServices.Marshal]::ReleaseComObject($installer)
    }
}

Write-Host "=========================================================" -ForegroundColor DarkCyan
Write-Host " ScamScaler Native Windows Release Build  (v$Version)" -ForegroundColor White
Write-Host "=========================================================" -ForegroundColor DarkCyan

# 1. Windows Version & x64
Write-Step 1 14 "Prüfe Windows-Version und Architektur"
if ($env:OS -ne "Windows_NT" -or -not [Environment]::Is64BitOperatingSystem) {
    Fail "Dieser Build muss auf Windows 10/11 (x64) ausgeführt werden."
}
$osBuild = [Environment]::OSVersion.Version.Build
if ($osBuild -lt 17763) {
    Fail "Windows Build $osBuild ist zu alt (benötigt mindestens Windows 10 1809 / Build 17763; empfohlen Windows 11)."
}
Write-Host "OK: Windows x64 (Build $osBuild)" -ForegroundColor Green

# 2. MSVC C++ Compiler & Windows SDK
Write-Step 2 14 "Prüfe MSVC C++20 Compiler und Windows SDK"
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    if (-not (Import-VsDevEnvironment)) {
        Fail "MSVC x64 C++ Compiler (cl.exe) nicht gefunden." `
             "winget install Microsoft.VisualStudio.2022.BuildTools --override `"--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended`""
    }
}
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    Fail "MSVC cl.exe konnte nicht aktiviert werden." "Starte 'x64 Native Tools Command Prompt for VS 2022' oder installiere VS 2022 C++ Build Tools."
}
$sdkPresent = ($env:WindowsSdkDir -and (Test-Path $env:WindowsSdkDir)) -or (Test-Path "C:\Program Files (x86)\Windows Kits\10\Include")
if (-not $sdkPresent) {
    Fail "Windows 10/11 SDK nicht gefunden." "Installiere 'Windows 11 SDK' über den Visual Studio Installer."
}
Write-Host "OK: cl.exe ($( (Get-Command cl.exe).Source )) + Windows SDK erkannt" -ForegroundColor Green

# 3. Qt 6 & QML
Write-Step 3 14 "Prüfe Qt 6 Installation und QML-Module"
$resolvedQt = Resolve-Qt6Directory $QtDir
if (-not $resolvedQt) {
    Fail "Qt 6 (MSVC x64) mit windeployqt.exe wurde nicht gefunden." `
         "Installiere Qt 6.6+ (MSVC 2019/2022 64-bit inkl. Qt Quick & Qt Multimedia) nach C:\Qt\ oder übergib -QtDir <Pfad>."
}
foreach ($reqMod in @("Qt6Core", "Qt6Quick", "Qt6QuickControls2", "Qt6Multimedia", "Qt6Network")) {
    $modPath = Join-Path $resolvedQt "lib\cmake\$reqMod\${reqMod}Config.cmake"
    if (-not (Test-Path $modPath)) {
        Fail "Fehlendes Qt-6-Modul: $reqMod" "Installiere '$reqMod' über den Qt Maintenance Tool Installer."
    }
}
$windeployqt = Join-Path $resolvedQt "bin\windeployqt.exe"
Write-Host "OK: Qt 6 gefunden unter $resolvedQt" -ForegroundColor Green

# 4. CMake & Ninja
Write-Step 4 14 "Prüfe CMake und Ninja"
if (-not (Get-Command cmake.exe -ErrorAction SilentlyContinue)) {
    Fail "CMake wurde nicht gefunden." "winget install Kitware.CMake"
}
$cmakeVerLine = (& cmake --version | Select-Object -First 1)
if ($cmakeVerLine -match '(\d+\.\d+\.\d+)') {
    if ([version]$Matches[1] -lt [version]"3.24.0") {
        Fail "CMake $($Matches[1]) ist zu alt (benötigt >= 3.24)." "winget upgrade Kitware.CMake"
    }
}
if (-not (Get-Command ninja.exe -ErrorAction SilentlyContinue)) {
    Fail "Ninja Build-Tool wurde nicht gefunden." "winget install Ninja-build.Ninja"
}
Write-Host "OK: $cmakeVerLine + Ninja" -ForegroundColor Green

# 5. .NET SDK & WiX Toolset v4
Write-Step 5 14 "Prüfe .NET SDK und WiX Toolset v4"
$dotnetTools = Join-Path $env:USERPROFILE ".dotnet\tools"
if ((Test-Path $dotnetTools) -and ($env:Path -notlike "*$dotnetTools*")) {
    $env:Path = "$dotnetTools;$env:Path"
}
if (-not (Get-Command dotnet.exe -ErrorAction SilentlyContinue)) {
    Fail ".NET SDK nicht gefunden (erforderlich für WiX Toolset v4)." "winget install Microsoft.DotNet.SDK.8"
}
if (-not (Get-Command wix.exe -ErrorAction SilentlyContinue)) {
    Fail "WiX Toolset v4 CLI ('wix') nicht gefunden." "dotnet tool install --global wix --version 4.0.5"
}
$wixVerRaw = (& wix --version).Trim()
$wixMajor = if ($wixVerRaw -match '^(\d+)\.') { [int]$Matches[1] } else { 4 }
$wixExtList = (& wix extension list -g 2>$null) -join "`n"
if ($wixExtList -notmatch "WixToolset\.UI\.wixext") {
    $uiExtSpec = if ($wixMajor -ge 5) { "WixToolset.UI.wixext/$wixMajor.0.0" } else { "WixToolset.UI.wixext/4.0.5" }
    Write-Host "Installiere fehlende WiX-Erweiterung $uiExtSpec ..." -ForegroundColor Yellow
    & wix extension add -g $uiExtSpec
    if ($LASTEXITCODE -ne 0) {
        Fail "WixToolset.UI.wixext konnte nicht installiert werden." "wix extension add -g $uiExtSpec"
    }
}
Write-Host "OK: .NET + WiX v$wixMajor ($wixVerRaw)" -ForegroundColor Green

# 6. Icon-Prüfung
Write-Step 6 14 "Prüfe Multi-Resolution-Anwendungsicon"
$iconPath = Join-Path $Root "resources\scamscaler.ico"
if (-not (Test-Path $iconPath)) {
    Fail "Icon fehlt: $iconPath" "Führe python scripts/generate_ico.py resources/scamscaler.png resources/scamscaler.ico aus."
}
Write-Host "OK: $iconPath ($((Get-Item $iconPath).Length) Bytes)" -ForegroundColor Green

# Optional Clean
if ($Clean) {
    Write-Host "Bereinige vorherige Build- und Deploy-Ordner..." -ForegroundColor DarkGray
    if (Test-Path $BuildDir) { Remove-Item $BuildDir -Recurse -Force }
    if (Test-Path $DeployDir) { Remove-Item $DeployDir -Recurse -Force }
}

# Auto-patch upstream chiaki-ng C99 VLAs for MSVC if cloned locally
$chiakiPatchScript = Join-Path $Root "scripts\patch-chiaki-msvc.ps1"
$chiakiSrcDir = Join-Path $Root "third_party\chiaki-ng\lib\src"
if ((Test-Path $chiakiPatchScript) -and (Test-Path $chiakiSrcDir)) {
    & $chiakiPatchScript -ChiakiDir (Join-Path $Root "third_party\chiaki-ng")
}

# 7. CMake Configure
Write-Step 7 14 "Konfiguriere x64 Release Build mit CMake + Ninja"
New-Item -ItemType Directory -Force -Path $BuildDir, $DistDir | Out-Null
$cmakeArgs = @(
    "-S", $Root,
    "-B", $BuildDir,
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_PREFIX_PATH=$resolvedQt",
    "-DSCAMSCALER_BUILD_TESTS=ON"
)
if ($UseVcpkg -and $env:VCPKG_ROOT -and (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"))) {
    $vcpkgManifest = Join-Path $Root "vcpkg.json"
    $vcpkgExe = Join-Path $env:VCPKG_ROOT "vcpkg.exe"
    $hasBaseline = (Test-Path $vcpkgManifest) -and ((Get-Content $vcpkgManifest -Raw) -match '"builtin-baseline"')
    if (-not $hasBaseline -and (Test-Path $vcpkgExe)) {
        Write-Host "Ergänze fehlende builtin-baseline in vcpkg.json automatisch..." -ForegroundColor Cyan
        Push-Location $Root
        try {
            & $vcpkgExe x-update-baseline --add-initial-baseline
        } finally {
            Pop-Location
        }
        $hasBaseline = (Test-Path $vcpkgManifest) -and ((Get-Content $vcpkgManifest -Raw) -match '"builtin-baseline"')
    }
    if ($hasBaseline) {
        $cmakeArgs += "-DCMAKE_TOOLCHAIN_FILE=$(Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake')"
    } else {
        Write-Host "Hinweis: vcpkg.json enthält kein 'builtin-baseline' - überspringe vcpkg-Toolchain." -ForegroundColor Yellow
    }
} elseif ($env:VCPKG_ROOT) {
    Write-Host "Hinweis: VCPKG_ROOT erkannt ($env:VCPKG_ROOT) - deaktiviert für Basis-Release-Build (optional mit -UseVcpkg)." -ForegroundColor DarkGray
}
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { Fail "CMake-Konfiguration fehlgeschlagen." }

# 8. Compile
Write-Step 8 14 "Kompiliere ScamScaler (Release x64)"
& cmake --build $BuildDir --config Release --parallel
if ($LASTEXITCODE -ne 0) { Fail "Kompilierung fehlgeschlagen." }

# 9. Automated Tests
Write-Step 9 14 "Führe automatisierte Tests aus (ctest)"
& ctest --test-dir $BuildDir --output-on-failure
if ($LASTEXITCODE -ne 0) { Fail "Mindestens ein automatisierter Test ist fehlgeschlagen." }

# 10. Clean Staging Deploy Directory
Write-Step 10 14 "Erstelle sauberes Deployment-Verzeichnis"
if (Test-Path $DeployDir) { Remove-Item $DeployDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DeployDir, (Join-Path $DeployDir "shaders") | Out-Null

$exeSrc = Join-Path $BuildDir "bin\ScamScaler.exe"
if (-not (Test-Path $exeSrc)) {
    Fail "Kompilierte Executable nicht gefunden: $exeSrc"
}
Copy-Item $exeSrc -Destination (Join-Path $DeployDir "ScamScaler.exe") -Force
Copy-Item (Join-Path $Root "THIRD_PARTY_NOTICES.md") -Destination $DeployDir -Force
Copy-Item (Join-Path $Root "LICENSE_AND_COMPLIANCE.md") -Destination $DeployDir -Force
Copy-Item (Join-Path $Root "shaders\*") -Destination (Join-Path $DeployDir "shaders") -Recurse -Force

# Copy optional RIFE model weights (downloaded by scripts/fetch-third-party.ps1)
$modelsSrc = Join-Path $Root "resources\models"
if (Test-Path $modelsSrc) {
    Copy-Item $modelsSrc -Destination (Join-Path $DeployDir "models") -Recurse -Force
    Write-Host "OK: Optionale KI-Modelle aus resources\models kopiert." -ForegroundColor Green
}

# Copy optional vcpkg / third-party runtime DLLs placed next to binary or in vcpkg_installed (never .pdb/.lib)
Get-ChildItem (Join-Path $BuildDir "bin") -Filter "*.dll" -ErrorAction SilentlyContinue |
    ForEach-Object { Copy-Item $_.FullName -Destination $DeployDir -Force }
$vcpkgBin = Join-Path $BuildDir "vcpkg_installed\x64-windows\bin"
if (Test-Path $vcpkgBin) {
    Get-ChildItem $vcpkgBin -Filter "*.dll" -ErrorAction SilentlyContinue |
        ForEach-Object { Copy-Item $_.FullName -Destination $DeployDir -Force }
    Write-Host "OK: Runtime-DLLs (FFmpeg/ncnn/Abhängigkeiten) aus vcpkg_installed kopiert." -ForegroundColor Green
}

# 11. windeployqt
Write-Step 11 14 "Deploye Qt-6-Bibliotheken, Plugins und QML-Module (windeployqt)"
& $windeployqt --release --qmldir (Join-Path $Root "qml") --compiler-runtime (Join-Path $DeployDir "ScamScaler.exe")
if ($LASTEXITCODE -ne 0) { Fail "windeployqt fehlgeschlagen." }

# Remove any dev leftovers that must never enter the MSI
Get-ChildItem $DeployDir -Recurse -File | Where-Object {
    $_.Extension -in @(".pdb", ".lib", ".exp", ".ilk")
} | Remove-Item -Force

# 12. Generate Harvest.wxs
Write-Step 12 14 "Erzeuge WiX-v4-Dateimanifest (Harvest.wxs)"
$harvestCount = New-HarvestWxs -SourceDir $DeployDir -OutPath $HarvestWxs
Write-Host "OK: $harvestCount zusätzliche Runtime-/Qt-/QML-Dateien erfasst." -ForegroundColor Green

# 13. Build MSI
Write-Step 13 14 "Erstelle MSI-Installer: $MsiName"
if (Test-Path $MsiPath) { Remove-Item $MsiPath -Force }
& wix build `
    (Join-Path $Root "installer\Product.wxs") `
    $HarvestWxs `
    -ext WixToolset.UI.wixext `
    -arch x64 `
    -d "ProductVersion=$Version" `
    -d "DeployDir=$DeployDir" `
    -d "IconPath=$iconPath" `
    -o $MsiPath
if ($LASTEXITCODE -ne 0) { Fail "WiX MSI-Erstellung fehlgeschlagen." }

# Generate SHA256SUMS.txt
$hash = (Get-FileHash $MsiPath -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $MsiName" | Out-File -Encoding ascii (Join-Path $DistDir "SHA256SUMS.txt")

# Optional Burn Bootstrapper if VC++ redist installer exists locally
if ($BuildBootstrapper) {
    $vcRedist = Join-Path $Root "installer\prereq\vc_redist.x64.exe"
    if (Test-Path $vcRedist) {
        $bundleOut = Join-Path $DistDir "ScamScaler-Bootstrap-$Version-x64.exe"
        & wix build (Join-Path $Root "installer\Bundle.wxs") `
            -ext WixToolset.Bal.wixext `
            -ext WixToolset.Util.wixext `
            -d "ProductVersion=$Version" `
            -d "MsiPath=$MsiPath" `
            -o $bundleOut
        if ($LASTEXITCODE -ne 0) { Fail "Burn-Bootstrapper-Erstellung fehlgeschlagen." }
        Write-Host "Bootstrapper erstellt: $bundleOut" -ForegroundColor Green
    } else {
        Write-Host "Hinweis: prereq\vc_redist.x64.exe nicht gefunden - Bootstrapper uebersprungen." -ForegroundColor Yellow
    }
}

# 14. Verify MSI contents & metadata
Write-Step 14 14 "Verifiziere MSI-Paket (Windows Installer COM)"
Verify-MsiPackage -PathToMsi $MsiPath -ExpectedVer $Version -ExpectedUpgrade $ExpectedUpgradeCode

if ($InstallTest) {
    Write-Host ""
    Write-Host "Starte stillen Installations-/Upgrade-Test..." -ForegroundColor Cyan
    $logPath = Join-Path $DistDir "msi-install-test.log"
    $proc = Start-Process -FilePath "msiexec.exe" -ArgumentList "/i `"$MsiPath`" /qn /norestart /l*v `"$logPath`"" -Wait -PassThru
    if ($proc.ExitCode -ne 0) {
        Fail "Stille MSI-Installation fehlgeschlagen (ExitCode $($proc.ExitCode)). Log: $logPath"
    }
    $installedExe = "C:\Program Files\ScamScaler\ScamScaler.exe"
    if (-not (Test-Path $installedExe)) {
        Fail "Installierte EXE fehlt nach msiexec: $installedExe"
    }
    Write-Host "OK: Installation erfolgreich geprüft ($installedExe)" -ForegroundColor Green
}

Write-Host ""
Write-Host "=========================================================" -ForegroundColor Green
Write-Host " RELEASE BUILD ERFOLGREICH" -ForegroundColor Green
Write-Host " MSI:      $MsiPath" -ForegroundColor White
Write-Host " SHA-256:  $hash" -ForegroundColor White
Write-Host " Portable: $DeployDir" -ForegroundColor White
Write-Host "=========================================================" -ForegroundColor Green

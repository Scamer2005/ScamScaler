# ScamScaler — Lokaler Windows-11-Build & MSI-Erstellung

Diese Anleitung beschreibt, wie du **ScamScaler** komplett eigenständig auf deinem **Windows-11-PC (x64)** kompilierst und den fertigen `.msi`-Installer baust — ohne Google AI Studio, ohne Browser-Server und ohne manuelles Zusammenkopieren von DLLs.

---

## 1. Einmalige Build-Voraussetzungen (nur Build-PC, nicht im MSI enthalten)

Öffne **PowerShell** und installiere die folgenden Werkzeuge **einmalig**:

```powershell
# 1. Visual Studio 2022 Build Tools inkl. C++20 Compiler & Windows 11 SDK
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"

# 2. CMake (>= 3.24) und Ninja
winget install Kitware.CMake
winget install Ninja-build.Ninja

# 3. .NET 8 SDK und WiX Toolset v4.0.5
winget install Microsoft.DotNet.SDK.8
dotnet tool install --global wix --version 4.0.5
wix extension add -g WixToolset.UI.wixext/4.0.5
wix extension add -g WixToolset.Bal.wixext/4.0.5
wix extension add -g WixToolset.Util.wixext/4.0.5
```

### Qt 6 (MSVC 64-bit) installieren
1. Lade den **Qt Online Installer** von `https://www.qt.io/download-qt-installer` herunter.
2. Wähle **Qt 6.6.3** (oder neueres Qt 6.x) → **MSVC 2019 64-bit** (oder **MSVC 2022 64-bit**).
3. Stelle sicher, dass folgende Module aktiviert sind:
   - `Qt Quick` / `Qt Quick Controls 2`
   - `Qt Multimedia`
   - `Qt Network`
4. Standardpfad ist `C:\Qt\6.x.x\msvc20xx_64` — `build-release.ps1` erkennt diesen automatisch.

### Optional für vollständige Remote-Play- / RIFE-Funktionen
- **Vulkan SDK 1.3.x:** `winget install KhronosGroup.VulkanSDK`
- **vcpkg** (optional für `ncnn`, `ffmpeg`, `opus`, `openssl`, `protobuf`): `VCPKG_ROOT` setzen — wird automatisch erkannt.
- **chiaki-ng Submodule (AGPL-3.0):**
  ```powershell
  git clone https://github.com/chiaki-ng/chiaki-ng.git native\third_party\chiaki-ng
  git -C native\third_party\chiaki-ng submodule update --init --recursive
  ```

---

## 2. Release-Build & MSI automatisch erstellen (ein Befehl)

1. Entpacke das ScamScaler-Projekt-ZIP (z. B. nach `C:\Projekte\ScamScaler`).
2. Öffne **PowerShell** in diesem Ordner.
3. Starte:

```powershell
powershell -ExecutionPolicy Bypass -File .\build-release.ps1
```

Falls Qt 6 in einem anderen Ordner liegt:

```powershell
powershell -ExecutionPolicy Bypass -File .\build-release.ps1 -QtDir "D:\Qt\6.7.2\msvc2022_64"
```

### Was `build-release.ps1` automatisch erledigt:
1. Prüft Windows-Version und x64-Architektur.
2. Sucht `cl.exe` (lädt `VsDevCmd.bat` automatisch) und Windows SDK.
3. Prüft Qt 6 inkl. `Qt6Core`, `Qt6Quick`, `Qt6QuickControls2`, `Qt6Multimedia`, `Qt6Network` und `windeployqt.exe`.
4. Prüft CMake (`>= 3.24`) und Ninja.
5. Prüft .NET SDK und WiX Toolset v4 inkl. `WixToolset.UI.wixext`.
6. Prüft das eingebettete Multi-Resolution-Icon `native\resources\scamscaler.ico`.
7. Konfiguriert einen optimierten x64-Release-Build mit CMake + Ninja.
8. Kompiliert `ScamScaler.exe` (inkl. eingebettetem Icon & Dateiversion aus `native\VERSION`).
9. Führt alle automatisierten Unit-Tests (`ctest`) aus und bricht bei Fehlern sofort ab.
10. Stellt ein sauberes Deployment-Verzeichnis unter `native\dist\deploy\ScamScaler\` zusammen.
11. Führt `windeployqt --release --qmldir qml --compiler-runtime` aus und entfernt eventuelle `.pdb`/`.lib`-Entwicklungsreste.
12. Generiert dynamisch `native\build\release\Harvest.wxs` für **alle** deployed Qt-DLLs, Plugins und QML-Module.
13. Baut `native\dist\ScamScaler-Setup-<VERSION>-x64.msi` und `native\dist\SHA256SUMS.txt`.
14. Validiert das fertige MSI über Windows Installer COM (`ProductName`, `ProductVersion`, `UpgradeCode`, Dateigröße, enthaltene Pflichtdateien wie `ScamScaler.exe`, `Qt6Core.dll`, `qwindows.dll`, `color_grade.hlsl`, `THIRD_PARTY_NOTICES.md`).

### Ergebnisse
- **Installierbares MSI:** `native\dist\ScamScaler-Setup-1.0.0-x64.msi`
- **SHA-256-Prüfsumme:** `native\dist\SHA256SUMS.txt`
- **Portabler Testordner (ohne Installation):** `native\dist\deploy\ScamScaler\ScamScaler.exe`

---

## 3. Optional: Debug-Build

```powershell
powershell -ExecutionPolicy Bypass -File .\build-debug.ps1 -Run
```

---

## 4. MSI-Installation & Upgrade testen

### Stille Installationsprüfung (PowerShell als Administrator)
```powershell
powershell -ExecutionPolicy Bypass -File .\build-release.ps1 -InstallTest
```

### In-Place-Upgrade testen
1. Installiere Version `1.0.0` über das MSI.
2. Erhöhe `native\VERSION` auf `1.0.1` (den `UpgradeCode` in `native\installer\Product.wxs` **niemals** ändern!).
3. Führe `.\build-release.ps1` erneut aus.
4. Installiere `ScamScaler-Setup-1.0.1-x64.msi` direkt über `1.0.0` — alle Benutzereinstellungen unter `%AppData%\ScamScaler` bleiben erhalten.

---

## 5. Optionale Web-Preview-Infrastruktur entfernen (nach erfolgreicher Windows-Verifikation)

Sobald der native Windows-Build und das MSI auf deinem PC erfolgreich laufen, kannst du alle temporären Web-/Browser-Dateien sicher per PowerShell entfernen:

```powershell
# Erst Vorschau anzeigen (löscht noch nichts)
powershell -ExecutionPolicy Bypass -File .\native\cleanup-web-preview.ps1

# Anschließend wirklich bereinigen
powershell -ExecutionPolicy Bypass -File .\native\cleanup-web-preview.ps1 -Apply
```

`native\` und `BUILDING.md` bleiben dabei vollständig erhalten.

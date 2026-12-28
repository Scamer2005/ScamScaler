# ScamScaler — Native Windows C++20 Build & MSI Guide

Die vollständige Schritt-für-Schritt-Anleitung für Windows 11 liegt in [`../BUILDING.md`](../BUILDING.md).

## Schnellstart (Windows 11 PowerShell)
```powershell
.\build-release.ps1
```
Erzeugt automatisch:
- `dist\ScamScaler-Setup-<VERSION>-x64.msi`
- `dist\SHA256SUMS.txt`
- `dist\deploy\ScamScaler\ScamScaler.exe` (portabel ohne Installation)

## Optional: Debug-Build
```powershell
.\build-debug.ps1 -Run
```

## Optional: Temporäre Web-Preview entfernen (erst nach erfolgreicher Windows-Verifikation)
```powershell
.\cleanup-web-preview.ps1          # Dry-Run Vorschau
.\cleanup-web-preview.ps1 -Apply   # Entfernt Web-Infrastruktur außerhalb von native\
```

## Plattformunabhängige Core-Tests unter Linux ausführen
```bash
g++ -std=c++20 -Isrc \
  src/pipeline/DuplicateFrameDetector.cpp \
  src/pipeline/ColorGradingMath.cpp \
  src/pipeline/PipelineSupervisor.cpp \
  src/input/KmTranslator.cpp \
  src/updater/SemVer.cpp \
  tests/core_math_test.cpp -o /tmp/scamscaler_core_tests && /tmp/scamscaler_core_tests
```

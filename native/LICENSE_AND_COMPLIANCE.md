# Lizenz- & Compliance-Analyse für ScamScaler

Dieses Dokument fasst die tatsächlichen Lizenzpflichten der integrierten Open-Source-Projekte zusammen. Vor einer Veröffentlichung von Binärpaketen (`.msi`) müssen sämtliche Pflichten erfüllt werden.

## 1. Übersicht der Referenzen & Bibliotheken

| Projekt | Lizenz | Nutzung in ScamScaler | Rechtliche Konsequenz |
| --- | --- | --- | --- |
| **Veyra** (`Likely7/Veyra-NRVideo`) | GPL-3.0 | Architektur- und Funktionsreferenz (kein blindes Kopieren RTX-spezifischer Module) | Wird GPL-3.0-Code direkt übernommen, muss das Gesamtprojekt unter GPL-3.0 stehen. |
| **chiaki-ng** (`chiaki-ng/chiaki-ng` / `libchiaki`) | **AGPL-3.0** | Verlinkung für PS5 Remote Play (Pairing, Video/Audio-Stream, Controller-Rückkanal) | **Stärkstes Copyleft:** Beim Distributieren eines Builds mit gelinkter `libchiaki` gilt AGPL-3.0 inkl. vollständigem korrespondierendem Quellcode-Angebot. |
| **rife-ncnn-vulkan** (`nihui/rife-ncnn-vulkan`) | MIT | Persistente Vulkan-Inference-Pipeline für Frame Generation | Copyright- & Lizenzhinweis in `THIRD_PARTY_NOTICES.md` beilegen. |
| **ncnn** (`Tencent/ncnn`) | BSD-3-Clause | Neuronales Inference-Backend via Vulkan | Copyright- & Lizenzhinweis beilegen; keine Namensnutzung zur Werbung. |
| **AMD FidelityFX SDK** (`FSR 1.0 EASU/RCAS`) | MIT | Räumliches Upscaling & Schärfen ohne Tensor Cores | Copyright- & Lizenzhinweis beilegen. |
| **Qt 6** (`Core`, `Gui`, `Quick`, `Multimedia`, `Network`) | LGPL-3.0 (dynamisch) | Native Windows-Oberfläche (QML/C++) | Dynamisches Linken (`.dll`) erforderlich + Hinweis, wie Benutzer Qt-Bibliotheken ersetzen können. |

## 2. Empfohlenes Lizenzmodell für ScamScaler

Da `libchiaki` unter **AGPL-3.0** steht und `Veyra-NRVideo` unter **GPL-3.0**, muss ein kombiniertes ScamScaler-Release (mit integriertem `libchiaki`) unter **AGPL-3.0-or-later** veröffentlicht werden.

### Pflichten bei jedem Release:
1. `LICENSE` (AGPL-3.0) und `THIRD_PARTY_NOTICES.md` im MSI mitinstallieren.
2. Korrespondierenden Quellcode (inkl. Submodule-Commits und Build-Skripten) auf GitHub veröffentlichen.
3. Keine Lizenzheader entfernen oder verschleiern.
4. Qt 6 dynamisch verlinken (`windeployqt6`).
5. RIFE-Modellgewichte (`rife-v4.6`) auf ihre jeweilige Upstream-Lizenz prüfen und separat dokumentieren.

## 3. Technische Nicht-Integration: RTX- & FSR-3.1-Ausschlüsse

- **DLSS / RTX Video SR / RTX Video HDR:** Proprietär und Tensor-Core-pflichtig. Auf GTX 1060 (Pascal SM 6.1) nicht lauffähig → **nicht integriert**.
- **AMD FSR 3.1 Frame Generation:** Erfordert Pre-Upscale-Motion-Vectors, Tiefenpuffer und Kameramatrizen direkt aus der Game-Engine. Ein HDMI-Capture- oder Remote-Play-Videostrom liefert diese Puffer nicht → **dokumentiert, nicht vorgetäuscht**.

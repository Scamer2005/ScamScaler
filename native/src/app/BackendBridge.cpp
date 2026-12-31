#include "app/BackendBridge.hpp"
#include "pipeline/RifeVulkanEngine.hpp"
#include "updater/ConfigStore.hpp"
#include "updater/SemVer.hpp"
#include <QMetaObject>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QCameraDevice>
#include <QStandardPaths>
#include <algorithm>
#include <cstring>

namespace scamscaler::app {

namespace {
double clampD(double v, double lo, double hi) {
    return std::clamp(v, lo, hi);
}
} // namespace

BackendBridge::BackendBridge(QObject* parent)
    : QObject(parent),
      gpuInfo_(gpu::GpuCapabilities::detectPrimaryAdapter()),
      updater_(SCAMSCALER_GITHUB_REPO, SCAMSCALER_VERSION),
      updateStatus_(QStringLiteral("Ready")) {
    if (gpuInfo_.recommendedPreset == gpu::HardwarePreset::Gtx1060_3GB) {
        qualityPreset_ = QStringLiteral("fast");
        internalHeight_ = 720;
        captureQuality_ = QStringLiteral("hd");
    } else {
        qualityPreset_ = QStringLiteral("balanced");
        internalHeight_ = 900;
        captureQuality_ = QStringLiteral("fhd");
    }

    applyColorPreset(QStringLiteral("neutral"));
    loadSettings();
    if (sourceKind_ == QStringLiteral("demo_sunset") || sourceKind_ == QStringLiteral("demo_night")) {
        sourceKind_ = QStringLiteral("local_pc");
    }
    if (updateStatus_.isEmpty()) {
        updateStatus_ = trText(QStringLiteral("Ready"), QStringLiteral("Bereit"));
    }

    connect(&mediaDevices_, &QMediaDevices::videoInputsChanged, this, &BackendBridge::refreshVideoDevices);
    refreshVideoDevices();
    ps5Status_ = ps5ModuleReady()
        ? (ps5Paired() ? trText(QStringLiteral("Paired — ready to connect"), QStringLiteral("Gekoppelt — bereit zum Verbinden"))
                       : trText(QStringLiteral("Not paired yet"), QStringLiteral("Noch nicht gekoppelt")))
        : trText(QStringLiteral("Setup required (run fetch-third-party.ps1 & rebuild)"), QStringLiteral("Modul fehlt (fetch-third-party.ps1 ausführen & neu bauen)"));
}

BackendBridge::~BackendBridge() {
    ps5_.stop();
    ps5Decoder_.shutdown();
}

QString BackendBridge::trText(const QString& en, const QString& de) const {
    return language_ == QStringLiteral("de") ? de : en;
}

QString BackendBridge::appVersion() const { return QStringLiteral(SCAMSCALER_VERSION); }
QString BackendBridge::configPath() const {
    return QString::fromStdString(updater::ConfigStore::configFilePath().string());
}

void BackendBridge::setLanguage(const QString& lang) {
    const QString normalized = (lang == QStringLiteral("de")) ? QStringLiteral("de") : QStringLiteral("en");
    if (language_ == normalized) return;
    language_ = normalized;
    updateStatus_ = trText(QStringLiteral("Ready"), QStringLiteral("Bereit"));
    emit languageChanged();
    emit updateStatusChanged();
    saveSettings();
}

void BackendBridge::setSourceKind(const QString& kind) {
    if (sourceKind_ == kind) return;
    sourceKind_ = kind;
    emit sourceKindChanged();
    emit pipelineChanged();
}

void BackendBridge::setShowHudOverlay(bool show) {
    if (showHudOverlay_ == show) return;
    showHudOverlay_ = show;
    emit displayChanged();
}

void BackendBridge::setFullscreenMode(bool fs) {
    if (fullscreenMode_ == fs) return;
    fullscreenMode_ = fs;
    emit displayChanged();
}

void BackendBridge::setCaptureFps(int fps) {
    const int c = std::clamp(fps, 15, 60);
    if (captureFps_ == c) return;
    captureFps_ = c;
    emit displayChanged();
}

void BackendBridge::setCaptureQuality(const QString& quality) {
    const QString q = (quality == QStringLiteral("fhd")) ? QStringLiteral("fhd") : QStringLiteral("hd");
    if (captureQuality_ == q) return;
    captureQuality_ = q;
    emit displayChanged();
}

QByteArray BackendBridge::selectedVideoDeviceId() const {
    if (selectedVideoDeviceIndex_ >= 0 && selectedVideoDeviceIndex_ < videoDeviceIds_.size()) {
        return videoDeviceIds_.at(selectedVideoDeviceIndex_);
    }
    return {};
}

void BackendBridge::setSelectedVideoDeviceIndex(int index) {
    const int maxIdx = static_cast<int>(videoDeviceIds_.size()) - 1;
    const int clamped = (maxIdx >= 0) ? std::clamp(index, 0, maxIdx) : 0;
    if (selectedVideoDeviceIndex_ == clamped) return;
    selectedVideoDeviceIndex_ = clamped;
    emit videoDevicesChanged();
    emit displayChanged();
}

void BackendBridge::refreshVideoDevices() {
    const QByteArray prevId = selectedVideoDeviceId();
    const auto inputs = QMediaDevices::videoInputs();
    QStringList names;
    QList<QByteArray> ids;
    int newIdx = 0;

    for (int i = 0; i < inputs.size(); ++i) {
        const auto& dev = inputs.at(i);
        names.append(dev.description().isEmpty()
            ? trText(QStringLiteral("Capture Device "), QStringLiteral("Aufnahmegerät ")) + QString::number(i + 1)
            : dev.description());
        ids.append(dev.id());
        if (!prevId.isEmpty() && dev.id() == prevId) {
            newIdx = i;
        }
    }

    videoDevices_ = names;
    videoDeviceIds_ = ids;
    selectedVideoDeviceIndex_ = newIdx;
    emit videoDevicesChanged();
    emit displayChanged();
}

void BackendBridge::setFrameGenEnabled(bool enabled) {
    if (frameGenEnabled_ == enabled) return;
    frameGenEnabled_ = enabled;
    qualityPreset_ = QStringLiteral("custom");
    emit pipelineChanged();
}

void BackendBridge::setFrameGenMode(const QString& mode) {
    const QString m = (mode == QStringLiteral("lite")) ? QStringLiteral("lite") : QStringLiteral("smooth");
    if (frameGenMode_ == m) return;
    frameGenMode_ = m;
    emit pipelineChanged();
}

void BackendBridge::setUpscalerMode(const QString& mode) {
    if (upscalerMode_ == mode) return;
    upscalerMode_ = mode;
    qualityPreset_ = QStringLiteral("custom");
    emit pipelineChanged();
}

void BackendBridge::setTargetFps(int fps) {
    const int c = std::clamp(fps, 30, 120);
    if (targetFps_ == c) return;
    targetFps_ = c;
    emit pipelineChanged();
}

void BackendBridge::setInternalHeight(int height) {
    if (internalHeight_ == height) return;
    internalHeight_ = height;
    qualityPreset_ = QStringLiteral("custom");
    emit pipelineChanged();
}

void BackendBridge::setSharpness(double value) {
    const double c = clampD(value, 0.0, 1.0);
    if (qFuzzyCompare(sharpness_, c)) return;
    sharpness_ = c;
    emit pipelineChanged();
}

void BackendBridge::setAutoSkipIdle(bool enabled) {
    if (autoSkipIdle_ == enabled) return;
    autoSkipIdle_ = enabled;
    emit pipelineChanged();
}

void BackendBridge::markColorCustom() {
    activeColorPreset_ = QStringLiteral("custom");
}

void BackendBridge::setSplitCompareEnabled(bool enabled) {
    if (splitCompareEnabled_ == enabled) return;
    splitCompareEnabled_ = enabled;
    emit colorChanged();
}

void BackendBridge::setSplitPosition(double pos) {
    const double c = clampD(pos, 0.05, 0.95);
    if (qFuzzyCompare(splitPosition_, c)) return;
    splitPosition_ = c;
    emit colorChanged();
}

void BackendBridge::setExposureEv(double v)  { color_.exposureEv = static_cast<float>(clampD(v, -2.0, 2.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setBrightness(double v)  { color_.brightness = static_cast<float>(clampD(v, -0.6, 0.6)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setContrast(double v)    { color_.contrast = static_cast<float>(clampD(v, 0.4, 1.8)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setSaturation(double v)  { color_.saturation = static_cast<float>(clampD(v, 0.0, 2.2)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setVibrance(double v)    { color_.vibrance = static_cast<float>(clampD(v, -1.0, 1.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setGamma(double v)       { color_.gamma = static_cast<float>(clampD(v, 0.5, 2.2)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setTemperature(double v) { color_.temperature = static_cast<float>(clampD(v, -1.0, 1.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setTint(double v)        { color_.tint = static_cast<float>(clampD(v, -1.0, 1.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setShadows(double v)     { color_.shadows = static_cast<float>(clampD(v, -1.0, 1.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setHighlights(double v)  { color_.highlights = static_cast<float>(clampD(v, -1.0, 1.0)); markColorCustom(); emit colorChanged(); }
void BackendBridge::setAcesToneMap(bool v)   { if (color_.acesToneMap == v) return; color_.acesToneMap = v; markColorCustom(); emit colorChanged(); }

void BackendBridge::setInputProfile(const QString& profile) {
    inputProfile_ = profile;
    if (profile == QStringLiteral("aim")) kmCfg_.profileMultiplier = 0.62f;
    else if (profile == QStringLiteral("car")) kmCfg_.profileMultiplier = 0.78f;
    else kmCfg_.profileMultiplier = 1.0f;
    emit inputChanged();
}
void BackendBridge::setSensitivityX(double v) { kmCfg_.sensitivityX = static_cast<float>(clampD(v, 0.1, 3.5)); emit inputChanged(); }
void BackendBridge::setSensitivityY(double v) { kmCfg_.sensitivityY = static_cast<float>(clampD(v, 0.1, 3.5)); emit inputChanged(); }
void BackendBridge::setDeadzone(double v)     { kmCfg_.deadzone = static_cast<float>(clampD(v, 0.0, 0.35)); emit inputChanged(); }
void BackendBridge::setCurveExponent(double v){ kmCfg_.curveExponent = static_cast<float>(clampD(v, 0.5, 3.0)); emit inputChanged(); }
void BackendBridge::setSmoothing(double v)    { kmCfg_.smoothing = static_cast<float>(clampD(v, 0.0, 0.8)); emit inputChanged(); }
void BackendBridge::setAcceleration(double v) { kmCfg_.acceleration = static_cast<float>(clampD(v, 0.0, 0.5)); emit inputChanged(); }
void BackendBridge::setInvertY(bool v)        { kmCfg_.invertY = v; emit inputChanged(); }

void BackendBridge::applyQualityPreset(const QString& presetId) {
    qualityPreset_ = presetId;
    frameGenEnabled_ = true;
    autoSkipIdle_ = true;
    targetFps_ = 60;
    if (presetId == QStringLiteral("fast")) {
        internalHeight_ = 720;
        frameGenMode_ = QStringLiteral("lite");
        upscalerMode_ = QStringLiteral("sharp");
        sharpness_ = 0.30;
        captureQuality_ = QStringLiteral("hd");
        emit toastRequested(trText(QStringLiteral("Fast preset active"), QStringLiteral("Schnell-Profil aktiv")), QStringLiteral("success"));
    } else if (presetId == QStringLiteral("high")) {
        internalHeight_ = 1080;
        frameGenMode_ = QStringLiteral("smooth");
        upscalerMode_ = QStringLiteral("crisp");
        sharpness_ = 0.48;
        captureQuality_ = QStringLiteral("fhd");
        emit toastRequested(trText(QStringLiteral("High preset active"), QStringLiteral("Hoch-Profil aktiv")), QStringLiteral("success"));
    } else {
        qualityPreset_ = QStringLiteral("balanced");
        internalHeight_ = 900;
        frameGenMode_ = QStringLiteral("smooth");
        upscalerMode_ = QStringLiteral("sharp");
        sharpness_ = 0.38;
        captureQuality_ = QStringLiteral("fhd");
        emit toastRequested(trText(QStringLiteral("Balanced preset active"), QStringLiteral("Normal-Profil aktiv")), QStringLiteral("success"));
    }
    emit pipelineChanged();
    emit displayChanged();
}

void BackendBridge::applyColorPreset(const QString& presetId) {
    pipeline::ColorGradingParams p{};
    if (presetId == QStringLiteral("vice")) {
        p.exposureEv = 0.08f; p.contrast = 1.16f; p.saturation = 1.24f;
        p.vibrance = 0.22f; p.temperature = 0.24f; p.tint = 0.06f;
        p.shadows = 0.10f; p.highlights = -0.10f; p.gamma = 0.96f;
    } else if (presetId == QStringLiteral("cinema")) {
        p.exposureEv = 0.16f; p.contrast = 1.12f; p.saturation = 1.06f;
        p.temperature = -0.05f; p.shadows = -0.08f; p.highlights = 0.12f;
        p.gamma = 1.02f; p.acesToneMap = true;
    } else if (presetId == QStringLiteral("night")) {
        p.exposureEv = 0.32f; p.contrast = 1.10f; p.saturation = 1.14f;
        p.shadows = 0.30f; p.highlights = -0.12f; p.gamma = 1.14f;
        p.temperature = -0.10f;
    } else if (presetId == QStringLiteral("crisp")) {
        p.exposureEv = 0.05f; p.contrast = 1.18f; p.saturation = 1.10f;
        p.vibrance = 0.18f; p.gamma = 0.98f;
    } else if (presetId == QStringLiteral("hdr")) {
        p.exposureEv = 0.12f; p.contrast = 1.22f; p.saturation = 1.18f;
        p.temperature = 0.16f; p.shadows = 0.14f; p.highlights = -0.16f;
        p.acesToneMap = true;
    }
    color_ = p;
    activeColorPreset_ = presetId;
    emit colorChanged();
}

void BackendBridge::resetColorGrading() {
    applyColorPreset(QStringLiteral("neutral"));
    emit toastRequested(trText(QStringLiteral("Colors reset"), QStringLiteral("Farben zurückgesetzt")), QStringLiteral("info"));
}

double BackendBridge::estimatedFrameTimeMs() const {
    const double base = sourceKind_ == QStringLiteral("local_pc") ? 2.1 : 3.2;
    const double scale = internalHeight_ <= 720 ? 1.0 : internalHeight_ <= 900 ? 1.4 : 2.0;
    const double fgFactor = frameGenMode_ == QStringLiteral("lite") ? 0.78 : 1.0;
    const double fg = frameGenEnabled_ ? 5.6 * scale * fgFactor : 0.0;
    const double up = upscalerMode_ == QStringLiteral("off") ? 0.0 : upscalerMode_ == QStringLiteral("crisp") ? 1.7 : 1.2;
    return base + fg + up;
}

bool BackendBridge::isSmooth60() const {
    return estimatedFrameTimeMs() <= 16.67;
}

void BackendBridge::saveSettings() {
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), updater::ConfigStore::kCurrentSchemaVersion);
    root.insert(QStringLiteral("language"), language_);
    root.insert(QStringLiteral("sourceKind"), sourceKind_);
    root.insert(QStringLiteral("showHudOverlay"), showHudOverlay_);
    root.insert(QStringLiteral("captureFps"), captureFps_);
    root.insert(QStringLiteral("captureQuality"), captureQuality_);
    root.insert(QStringLiteral("qualityPreset"), qualityPreset_);
    root.insert(QStringLiteral("frameGenEnabled"), frameGenEnabled_);
    root.insert(QStringLiteral("frameGenMode"), frameGenMode_);
    root.insert(QStringLiteral("upscalerMode"), upscalerMode_);
    root.insert(QStringLiteral("targetFps"), targetFps_);
    root.insert(QStringLiteral("internalHeight"), internalHeight_);
    root.insert(QStringLiteral("sharpness"), sharpness_);
    root.insert(QStringLiteral("autoSkipIdle"), autoSkipIdle_);

    QJsonObject c;
    c.insert(QStringLiteral("preset"), activeColorPreset_);
    c.insert(QStringLiteral("exposureEv"), static_cast<double>(color_.exposureEv));
    c.insert(QStringLiteral("brightness"), static_cast<double>(color_.brightness));
    c.insert(QStringLiteral("contrast"), static_cast<double>(color_.contrast));
    c.insert(QStringLiteral("saturation"), static_cast<double>(color_.saturation));
    c.insert(QStringLiteral("vibrance"), static_cast<double>(color_.vibrance));
    c.insert(QStringLiteral("gamma"), static_cast<double>(color_.gamma));
    c.insert(QStringLiteral("temperature"), static_cast<double>(color_.temperature));
    c.insert(QStringLiteral("tint"), static_cast<double>(color_.tint));
    c.insert(QStringLiteral("shadows"), static_cast<double>(color_.shadows));
    c.insert(QStringLiteral("highlights"), static_cast<double>(color_.highlights));
    c.insert(QStringLiteral("acesToneMap"), color_.acesToneMap);
    root.insert(QStringLiteral("color"), c);

    QJsonObject inp;
    inp.insert(QStringLiteral("profile"), inputProfile_);
    inp.insert(QStringLiteral("sensitivityX"), static_cast<double>(kmCfg_.sensitivityX));
    inp.insert(QStringLiteral("sensitivityY"), static_cast<double>(kmCfg_.sensitivityY));
    inp.insert(QStringLiteral("deadzone"), static_cast<double>(kmCfg_.deadzone));
    inp.insert(QStringLiteral("curveExponent"), static_cast<double>(kmCfg_.curveExponent));
    inp.insert(QStringLiteral("smoothing"), static_cast<double>(kmCfg_.smoothing));
    inp.insert(QStringLiteral("acceleration"), static_cast<double>(kmCfg_.acceleration));
    inp.insert(QStringLiteral("invertY"), kmCfg_.invertY);
    root.insert(QStringLiteral("input"), inp);

    QJsonObject ps5Obj;
    ps5Obj.insert(QStringLiteral("host"), ps5Host_);
    ps5Obj.insert(QStringLiteral("accountId"), ps5AccountId_);
    ps5Obj.insert(QStringLiteral("registKeyHex"), ps5RegistKeyHex_);
    ps5Obj.insert(QStringLiteral("morningHex"), ps5MorningHex_);
    root.insert(QStringLiteral("ps5"), ps5Obj);

    const auto dir = updater::ConfigStore::appDataDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    QFile file(QString::fromStdString(updater::ConfigStore::configFilePath().string()));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
        emit toastRequested(trText(QStringLiteral("Settings saved"), QStringLiteral("Einstellungen gespeichert")), QStringLiteral("success"));
    }
}

void BackendBridge::loadSettings() {
    QFile file(QString::fromStdString(updater::ConfigStore::configFilePath().string()));
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) return;

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("language"))) {
        language_ = root.value(QStringLiteral("language")).toString() == QStringLiteral("de") ? QStringLiteral("de") : QStringLiteral("en");
    }
    if (root.contains(QStringLiteral("sourceKind"))) sourceKind_ = root.value(QStringLiteral("sourceKind")).toString(sourceKind_);
    if (root.contains(QStringLiteral("showHudOverlay"))) showHudOverlay_ = root.value(QStringLiteral("showHudOverlay")).toBool(showHudOverlay_);
    if (root.contains(QStringLiteral("captureFps"))) captureFps_ = std::clamp(root.value(QStringLiteral("captureFps")).toInt(captureFps_), 15, 60);
    if (root.contains(QStringLiteral("captureQuality"))) captureQuality_ = root.value(QStringLiteral("captureQuality")).toString(captureQuality_);
    if (root.contains(QStringLiteral("qualityPreset"))) qualityPreset_ = root.value(QStringLiteral("qualityPreset")).toString(qualityPreset_);
    if (root.contains(QStringLiteral("frameGenEnabled"))) frameGenEnabled_ = root.value(QStringLiteral("frameGenEnabled")).toBool(frameGenEnabled_);
    if (root.contains(QStringLiteral("frameGenMode"))) frameGenMode_ = root.value(QStringLiteral("frameGenMode")).toString(frameGenMode_);
    if (root.contains(QStringLiteral("upscalerMode"))) upscalerMode_ = root.value(QStringLiteral("upscalerMode")).toString(upscalerMode_);
    if (root.contains(QStringLiteral("targetFps"))) targetFps_ = std::clamp(root.value(QStringLiteral("targetFps")).toInt(targetFps_), 30, 120);
    if (root.contains(QStringLiteral("internalHeight"))) internalHeight_ = root.value(QStringLiteral("internalHeight")).toInt(internalHeight_);
    if (root.contains(QStringLiteral("sharpness"))) sharpness_ = clampD(root.value(QStringLiteral("sharpness")).toDouble(sharpness_), 0.0, 1.0);
    if (root.contains(QStringLiteral("autoSkipIdle"))) autoSkipIdle_ = root.value(QStringLiteral("autoSkipIdle")).toBool(autoSkipIdle_);

    const QJsonObject c = root.value(QStringLiteral("color")).toObject();
    if (!c.isEmpty()) {
        activeColorPreset_ = c.value(QStringLiteral("preset")).toString(activeColorPreset_);
        color_.exposureEv = static_cast<float>(clampD(c.value(QStringLiteral("exposureEv")).toDouble(0.0), -2.0, 2.0));
        color_.brightness = static_cast<float>(clampD(c.value(QStringLiteral("brightness")).toDouble(0.0), -0.6, 0.6));
        color_.contrast = static_cast<float>(clampD(c.value(QStringLiteral("contrast")).toDouble(1.0), 0.4, 1.8));
        color_.saturation = static_cast<float>(clampD(c.value(QStringLiteral("saturation")).toDouble(1.0), 0.0, 2.2));
        color_.vibrance = static_cast<float>(clampD(c.value(QStringLiteral("vibrance")).toDouble(0.0), -1.0, 1.0));
        color_.gamma = static_cast<float>(clampD(c.value(QStringLiteral("gamma")).toDouble(1.0), 0.5, 2.2));
        color_.temperature = static_cast<float>(clampD(c.value(QStringLiteral("temperature")).toDouble(0.0), -1.0, 1.0));
        color_.tint = static_cast<float>(clampD(c.value(QStringLiteral("tint")).toDouble(0.0), -1.0, 1.0));
        color_.shadows = static_cast<float>(clampD(c.value(QStringLiteral("shadows")).toDouble(0.0), -1.0, 1.0));
        color_.highlights = static_cast<float>(clampD(c.value(QStringLiteral("highlights")).toDouble(0.0), -1.0, 1.0));
        color_.acesToneMap = c.value(QStringLiteral("acesToneMap")).toBool(false);
    }

    const QJsonObject inp = root.value(QStringLiteral("input")).toObject();
    if (!inp.isEmpty()) {
        setInputProfile(inp.value(QStringLiteral("profile")).toString(QStringLiteral("foot")));
        kmCfg_.sensitivityX = static_cast<float>(clampD(inp.value(QStringLiteral("sensitivityX")).toDouble(1.0), 0.1, 3.5));
        kmCfg_.sensitivityY = static_cast<float>(clampD(inp.value(QStringLiteral("sensitivityY")).toDouble(0.85), 0.1, 3.5));
        kmCfg_.deadzone = static_cast<float>(clampD(inp.value(QStringLiteral("deadzone")).toDouble(0.09), 0.0, 0.35));
        kmCfg_.curveExponent = static_cast<float>(clampD(inp.value(QStringLiteral("curveExponent")).toDouble(1.35), 0.5, 3.0));
        kmCfg_.smoothing = static_cast<float>(clampD(inp.value(QStringLiteral("smoothing")).toDouble(0.18), 0.0, 0.8));
        kmCfg_.acceleration = static_cast<float>(clampD(inp.value(QStringLiteral("acceleration")).toDouble(0.08), 0.0, 0.5));
        kmCfg_.invertY = inp.value(QStringLiteral("invertY")).toBool(false);
    }

    const QJsonObject ps5Obj = root.value(QStringLiteral("ps5")).toObject();
    if (!ps5Obj.isEmpty()) {
        ps5Host_ = ps5Obj.value(QStringLiteral("host")).toString();
        ps5AccountId_ = ps5Obj.value(QStringLiteral("accountId")).toString();
        ps5RegistKeyHex_ = ps5Obj.value(QStringLiteral("registKeyHex")).toString();
        ps5MorningHex_ = ps5Obj.value(QStringLiteral("morningHex")).toString();
    }

    emit languageChanged();
    emit sourceKindChanged();
    emit displayChanged();
    emit pipelineChanged();
    emit colorChanged();
    emit inputChanged();
    emit ps5Changed();
}

void BackendBridge::resetAllSettings() {
    sourceKind_ = QStringLiteral("local_pc");
    showHudOverlay_ = false;
    captureFps_ = 30;
    applyQualityPreset(gpuInfo_.recommendedPreset == gpu::HardwarePreset::Gtx1060_3GB ? QStringLiteral("fast") : QStringLiteral("balanced"));
    applyColorPreset(QStringLiteral("neutral"));
    kmCfg_ = input::MouseTranslationConfig{};
    inputProfile_ = QStringLiteral("foot");
    splitCompareEnabled_ = false;
    emit sourceKindChanged();
    emit displayChanged();
    emit inputChanged();
    emit toastRequested(trText(QStringLiteral("Defaults restored"), QStringLiteral("Standardwerte wiederhergestellt")), QStringLiteral("info"));
}

bool BackendBridge::ps5ModuleReady() const {
    return sources::ChiakiRemotePlaySource::isModuleAvailable();
}

bool BackendBridge::ffmpegModuleReady() const {
    return pipeline::FfmpegVideoDecoder::isAvailable();
}

bool BackendBridge::rifeModuleReady() const {
    return pipeline::RifeVulkanEngine::isModuleAvailable();
}

void BackendBridge::setPs5FrameCallback(std::function<void(QImage)> cb) {
    std::scoped_lock lk(ps5FrameCbMutex_);
    ps5FrameCb_ = std::move(cb);
}

bool BackendBridge::sendPs5ControllerState(const input::Ps5ControllerState& state) {
    if (!ps5_.isConnected()) return false;
    return ps5_.sendFullControllerState(state);
}

void BackendBridge::setPs5Host(const QString& host) {
    const QString trimmed = host.trimmed();
    if (ps5Host_ == trimmed) return;
    ps5Host_ = trimmed;
    emit ps5Changed();
}

void BackendBridge::setPs5AccountId(const QString& accountId) {
    const QString trimmed = accountId.trimmed();
    if (ps5AccountId_ == trimmed) return;
    ps5AccountId_ = trimmed;
    emit ps5Changed();
}

void BackendBridge::pairPs5(const QString& pin8Digits) {
    const QString pin = pin8Digits.trimmed();
    if (!ps5ModuleReady()) {
        ps5Status_ = trText(QStringLiteral("Setup required (run fetch-third-party.ps1 & rebuild)"),
                            QStringLiteral("Modul fehlt (fetch-third-party.ps1 ausführen & neu bauen)"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }
    if (ps5Host_.isEmpty() || ps5AccountId_.isEmpty() || pin.size() != 8) {
        ps5Status_ = trText(QStringLiteral("Enter PS5 IP, account ID, and 8-digit PIN"),
                            QStringLiteral("Bitte PS5-IP, Konto-ID und 8-stelligen PIN eingeben"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }

    ps5Status_ = trText(QStringLiteral("Pairing with PS5..."), QStringLiteral("Kopple mit PS5..."));
    emit ps5Changed();

    ps5_.pairAsync(ps5Host_.toStdString(), ps5AccountId_.toStdString(), pin.toStdString(),
        [this](sources::Ps5PairingResult res) {
            QMetaObject::invokeMethod(this, [this, res = std::move(res)]() {
                if (res.success) {
                    const QByteArray rk(reinterpret_cast<const char*>(res.registKey), 16);
                    const QByteArray mk(reinterpret_cast<const char*>(res.morning), 16);
                    ps5RegistKeyHex_ = QString::fromLatin1(rk.toHex());
                    ps5MorningHex_ = QString::fromLatin1(mk.toHex());
                    ps5Status_ = trText(QStringLiteral("Paired! Ready to connect"), QStringLiteral("Gekoppelt! Bereit zum Verbinden"));
                    saveSettings();
                    emit toastRequested(ps5Status_, QStringLiteral("success"));
                } else {
                    ps5Status_ = QString::fromStdString(res.message);
                    emit toastRequested(ps5Status_, QStringLiteral("info"));
                }
                emit ps5Changed();
            }, Qt::QueuedConnection);
        });
}

void BackendBridge::connectPs5() {
    if (!ps5ModuleReady()) {
        ps5Status_ = trText(QStringLiteral("Setup required (run fetch-third-party.ps1 & rebuild)"),
                            QStringLiteral("Modul fehlt (fetch-third-party.ps1 ausführen & neu bauen)"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }
    if (!ps5Paired() || ps5Host_.isEmpty()) {
        ps5Status_ = trText(QStringLiteral("Pair your PS5 first"), QStringLiteral("Bitte zuerst deine PS5 koppeln"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }
    const QByteArray rk = QByteArray::fromHex(ps5RegistKeyHex_.toLatin1());
    const QByteArray mk = QByteArray::fromHex(ps5MorningHex_.toLatin1());
    std::uint8_t rkBuf[16]{};
    std::uint8_t mkBuf[16]{};
    if (rk.size() == 16 && mk.size() == 16) {
        std::memcpy(rkBuf, rk.constData(), 16);
        std::memcpy(mkBuf, mk.constData(), 16);
    }
    if (!ffmpegModuleReady()) {
        ps5Status_ = trText(QStringLiteral("FFmpeg decoder missing — rebuild with -UseVcpkg"),
                            QStringLiteral("FFmpeg-Decoder fehlt — mit -UseVcpkg neu bauen"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }

    ps5_.stop();
    ps5Decoder_.shutdown();

    const bool decOk = ps5Decoder_.initialize(false /* H.264 */, [this](QImage frame) {
        std::function<void(QImage)> cb;
        {
            std::scoped_lock lk(ps5FrameCbMutex_);
            cb = ps5FrameCb_;
        }
        if (cb) cb(std::move(frame));
    });
    if (!decOk) {
        ps5Status_ = trText(QStringLiteral("Could not start video decoder"),
                            QStringLiteral("Video-Decoder konnte nicht gestartet werden"));
        emit ps5Changed();
        emit toastRequested(ps5Status_, QStringLiteral("info"));
        return;
    }

    const std::uint32_t w = internalHeight_ <= 720 ? 1280u : 1920u;
    const std::uint32_t h = internalHeight_ <= 720 ? 720u : 1080u;
    ps5_.configure(ps5Host_.toStdString(), rkBuf, mkBuf, w, h, 60u, 15000u);
    const bool started = ps5_.startStream([this](const std::uint8_t* data, std::size_t size) {
        return ps5Decoder_.decodePacket(data, size);
    });
    if (started) {
        ps5Status_ = trText(QStringLiteral("Connected to PS5"), QStringLiteral("Mit PS5 verbunden"));
        emit toastRequested(ps5Status_, QStringLiteral("success"));
    } else {
        ps5Decoder_.shutdown();
        ps5Status_ = trText(QStringLiteral("Could not connect — check PS5 power & IP"),
                            QStringLiteral("Verbindung fehlgeschlagen — PS5 & IP prüfen"));
        emit toastRequested(ps5Status_, QStringLiteral("info"));
    }
    emit ps5Changed();
}

void BackendBridge::disconnectPs5() {
    ps5_.stop();
    ps5Decoder_.shutdown();
    ps5Status_ = ps5Paired()
        ? trText(QStringLiteral("Disconnected — ready to connect"), QStringLiteral("Getrennt — bereit zum Verbinden"))
        : trText(QStringLiteral("Not paired yet"), QStringLiteral("Noch nicht gekoppelt"));
    emit ps5Changed();
}

void BackendBridge::forgetPs5() {
    ps5_.stop();
    ps5Decoder_.shutdown();
    ps5RegistKeyHex_.clear();
    ps5MorningHex_.clear();
    ps5Status_ = trText(QStringLiteral("Pairing removed"), QStringLiteral("Kopplung entfernt"));
    saveSettings();
    emit ps5Changed();
}

void BackendBridge::checkForUpdates() {
    updateStatus_ = trText(QStringLiteral("Checking..."), QStringLiteral("Prüfe..."));
    emit updateStatusChanged();

    const QUrl apiUrl(QStringLiteral("https://api.github.com/repos/") + QStringLiteral(SCAMSCALER_GITHUB_REPO) + QStringLiteral("/releases/latest"));
    QNetworkRequest req(apiUrl);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "ScamScaler-Desktop/" SCAMSCALER_VERSION);
    req.setTransferTimeout(8000);

    QNetworkReply* reply = networkManager_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray payload = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto netErr = reply->error();
        reply->deleteLater();

        if (httpStatus == 404) {
            updateStatus_ = trText(QStringLiteral("No newer version"), QStringLiteral("Keine neuere Version"));
        } else if (httpStatus == 403 || httpStatus == 429) {
            updateStatus_ = trText(QStringLiteral("Busy — try later"), QStringLiteral("Später erneut versuchen"));
        } else if (netErr != QNetworkReply::NoError || httpStatus != 200) {
            updateStatus_ = trText(QStringLiteral("Offline — try later"), QStringLiteral("Offline — später erneut"));
        } else {
            const QJsonDocument doc = QJsonDocument::fromJson(payload);
            const QString tag = doc.object().value(QStringLiteral("tag_name")).toString().trimmed();
            const auto latest = updater::SemVer::parse(tag.toStdString());
            const auto current = updater::SemVer::parse(SCAMSCALER_VERSION);
            if (latest.valid && current.valid && latest > current) {
                const QString cleanVer = tag.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? tag.mid(1) : tag;
                updateStatus_ = trText(QStringLiteral("Update available: v"), QStringLiteral("Update verfügbar: v")) + cleanVer;
            } else {
                updateStatus_ = trText(QStringLiteral("Up to date"), QStringLiteral("Auf dem neuesten Stand"));
            }
        }
        emit updateStatusChanged();
        emit toastRequested(updateStatus_, QStringLiteral("info"));
    });
}

} // namespace scamscaler::app

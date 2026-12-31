#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QMediaDevices>
#include <QImage>
#include <functional>
#include <mutex>
#include "gpu/GpuCapabilities.hpp"
#include "updater/GitHubUpdater.hpp"
#include "pipeline/ColorGradingMath.hpp"
#include "pipeline/FfmpegVideoDecoder.hpp"
#include "input/KmTranslator.hpp"
#include "input/Ps5InputMapper.hpp"
#include "sources/ChiakiRemotePlaySource.hpp"

namespace scamscaler::app {

class BackendBridge : public QObject {
    Q_OBJECT
    // App & Language
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)

    // Source & Display
    Q_PROPERTY(QString sourceKind READ sourceKind WRITE setSourceKind NOTIFY sourceKindChanged)
    Q_PROPERTY(bool showHudOverlay READ showHudOverlay WRITE setShowHudOverlay NOTIFY displayChanged)
    Q_PROPERTY(bool fullscreenMode READ fullscreenMode WRITE setFullscreenMode NOTIFY displayChanged)
    Q_PROPERTY(int captureFps READ captureFps WRITE setCaptureFps NOTIFY displayChanged)
    Q_PROPERTY(QString captureQuality READ captureQuality WRITE setCaptureQuality NOTIFY displayChanged)
    Q_PROPERTY(QStringList videoDevices READ videoDevices NOTIFY videoDevicesChanged)
    Q_PROPERTY(int selectedVideoDeviceIndex READ selectedVideoDeviceIndex WRITE setSelectedVideoDeviceIndex NOTIFY videoDevicesChanged)

    // Performance, Frame Generation & Upscaler
    Q_PROPERTY(QString qualityPreset READ qualityPreset NOTIFY pipelineChanged)
    Q_PROPERTY(bool frameGenEnabled READ frameGenEnabled WRITE setFrameGenEnabled NOTIFY pipelineChanged)
    Q_PROPERTY(QString frameGenMode READ frameGenMode WRITE setFrameGenMode NOTIFY pipelineChanged)
    Q_PROPERTY(QString upscalerMode READ upscalerMode WRITE setUpscalerMode NOTIFY pipelineChanged)
    Q_PROPERTY(int targetFps READ targetFps WRITE setTargetFps NOTIFY pipelineChanged)
    Q_PROPERTY(int internalHeight READ internalHeight WRITE setInternalHeight NOTIFY pipelineChanged)
    Q_PROPERTY(double sharpness READ sharpness WRITE setSharpness NOTIFY pipelineChanged)
    Q_PROPERTY(bool autoSkipIdle READ autoSkipIdle WRITE setAutoSkipIdle NOTIFY pipelineChanged)

    // Color & Compare
    Q_PROPERTY(QString activeColorPreset READ activeColorPreset NOTIFY colorChanged)
    Q_PROPERTY(bool splitCompareEnabled READ splitCompareEnabled WRITE setSplitCompareEnabled NOTIFY colorChanged)
    Q_PROPERTY(double splitPosition READ splitPosition WRITE setSplitPosition NOTIFY colorChanged)
    Q_PROPERTY(double exposureEv READ exposureEv WRITE setExposureEv NOTIFY colorChanged)
    Q_PROPERTY(double brightness READ brightness WRITE setBrightness NOTIFY colorChanged)
    Q_PROPERTY(double contrast READ contrast WRITE setContrast NOTIFY colorChanged)
    Q_PROPERTY(double saturation READ saturation WRITE setSaturation NOTIFY colorChanged)
    Q_PROPERTY(double vibrance READ vibrance WRITE setVibrance NOTIFY colorChanged)
    Q_PROPERTY(double gamma READ gamma WRITE setGamma NOTIFY colorChanged)
    Q_PROPERTY(double temperature READ temperature WRITE setTemperature NOTIFY colorChanged)
    Q_PROPERTY(double tint READ tint WRITE setTint NOTIFY colorChanged)
    Q_PROPERTY(double shadows READ shadows WRITE setShadows NOTIFY colorChanged)
    Q_PROPERTY(double highlights READ highlights WRITE setHighlights NOTIFY colorChanged)
    Q_PROPERTY(bool acesToneMap READ acesToneMap WRITE setAcesToneMap NOTIFY colorChanged)

    // Controls (experimental)
    Q_PROPERTY(QString inputProfile READ inputProfile WRITE setInputProfile NOTIFY inputChanged)
    Q_PROPERTY(double sensitivityX READ sensitivityX WRITE setSensitivityX NOTIFY inputChanged)
    Q_PROPERTY(double sensitivityY READ sensitivityY WRITE setSensitivityY NOTIFY inputChanged)
    Q_PROPERTY(double deadzone READ deadzone WRITE setDeadzone NOTIFY inputChanged)
    Q_PROPERTY(double curveExponent READ curveExponent WRITE setCurveExponent NOTIFY inputChanged)
    Q_PROPERTY(double smoothing READ smoothing WRITE setSmoothing NOTIFY inputChanged)
    Q_PROPERTY(double acceleration READ acceleration WRITE setAcceleration NOTIFY inputChanged)
    Q_PROPERTY(bool invertY READ invertY WRITE setInvertY NOTIFY inputChanged)

    // PS5 Remote Play (chiaki-ng) & optional engine availability
    Q_PROPERTY(bool ps5ModuleReady READ ps5ModuleReady CONSTANT)
    Q_PROPERTY(bool ffmpegModuleReady READ ffmpegModuleReady CONSTANT)
    Q_PROPERTY(bool rifeModuleReady READ rifeModuleReady CONSTANT)
    Q_PROPERTY(QString ps5Host READ ps5Host WRITE setPs5Host NOTIFY ps5Changed)
    Q_PROPERTY(QString ps5AccountId READ ps5AccountId WRITE setPs5AccountId NOTIFY ps5Changed)
    Q_PROPERTY(bool ps5Paired READ ps5Paired NOTIFY ps5Changed)
    Q_PROPERTY(bool ps5Connected READ ps5Connected NOTIFY ps5Changed)
    Q_PROPERTY(QString ps5Status READ ps5Status NOTIFY ps5Changed)

    // Updates
    Q_PROPERTY(QString updateStatus READ updateStatus NOTIFY updateStatusChanged)

public:
    explicit BackendBridge(QObject* parent = nullptr);
    ~BackendBridge() override;

    QString language() const { return language_; }
    QString appVersion() const;
    QString configPath() const;

    QString sourceKind() const { return sourceKind_; }
    bool showHudOverlay() const { return showHudOverlay_; }
    bool fullscreenMode() const { return fullscreenMode_; }
    int captureFps() const { return captureFps_; }
    QString captureQuality() const { return captureQuality_; }
    QStringList videoDevices() const { return videoDevices_; }
    int selectedVideoDeviceIndex() const { return selectedVideoDeviceIndex_; }
    QByteArray selectedVideoDeviceId() const;

    QString qualityPreset() const { return qualityPreset_; }
    bool frameGenEnabled() const { return frameGenEnabled_; }
    QString frameGenMode() const { return frameGenMode_; }
    QString upscalerMode() const { return upscalerMode_; }
    int targetFps() const { return targetFps_; }
    int internalHeight() const { return internalHeight_; }
    double sharpness() const { return sharpness_; }
    bool autoSkipIdle() const { return autoSkipIdle_; }

    QString activeColorPreset() const { return activeColorPreset_; }
    bool splitCompareEnabled() const { return splitCompareEnabled_; }
    double splitPosition() const { return splitPosition_; }
    double exposureEv() const { return static_cast<double>(color_.exposureEv); }
    double brightness() const { return static_cast<double>(color_.brightness); }
    double contrast() const { return static_cast<double>(color_.contrast); }
    double saturation() const { return static_cast<double>(color_.saturation); }
    double vibrance() const { return static_cast<double>(color_.vibrance); }
    double gamma() const { return static_cast<double>(color_.gamma); }
    double temperature() const { return static_cast<double>(color_.temperature); }
    double tint() const { return static_cast<double>(color_.tint); }
    double shadows() const { return static_cast<double>(color_.shadows); }
    double highlights() const { return static_cast<double>(color_.highlights); }
    bool acesToneMap() const { return color_.acesToneMap; }

    const pipeline::ColorGradingParams& currentColorParams() const { return color_; }

    QString inputProfile() const { return inputProfile_; }
    double sensitivityX() const { return static_cast<double>(kmCfg_.sensitivityX); }
    double sensitivityY() const { return static_cast<double>(kmCfg_.sensitivityY); }
    double deadzone() const { return static_cast<double>(kmCfg_.deadzone); }
    double curveExponent() const { return static_cast<double>(kmCfg_.curveExponent); }
    double smoothing() const { return static_cast<double>(kmCfg_.smoothing); }
    double acceleration() const { return static_cast<double>(kmCfg_.acceleration); }
    bool invertY() const { return kmCfg_.invertY; }

    bool ps5ModuleReady() const;
    bool ffmpegModuleReady() const;
    bool rifeModuleReady() const;
    QString ps5Host() const { return ps5Host_; }
    QString ps5AccountId() const { return ps5AccountId_; }
    bool ps5Paired() const { return ps5RegistKeyHex_.size() == 32 && ps5MorningHex_.size() == 32; }
    bool ps5Connected() const { return ps5_.isConnected(); }
    QString ps5Status() const { return ps5Status_; }

    const input::MouseTranslationConfig& currentMouseConfig() const { return kmCfg_; }
    void setPs5FrameCallback(std::function<void(QImage)> cb);
    bool sendPs5ControllerState(const input::Ps5ControllerState& state);

    QString updateStatus() const { return updateStatus_; }

    void setPs5Host(const QString& host);
    void setPs5AccountId(const QString& accountId);
    void setLanguage(const QString& lang);
    void setSourceKind(const QString& kind);
    void setShowHudOverlay(bool show);
    void setFullscreenMode(bool fs);
    void setCaptureFps(int fps);
    void setCaptureQuality(const QString& quality);
    void setSelectedVideoDeviceIndex(int index);
    void setFrameGenEnabled(bool enabled);
    void setFrameGenMode(const QString& mode);
    void setUpscalerMode(const QString& mode);
    void setTargetFps(int fps);
    void setInternalHeight(int height);
    void setSharpness(double value);
    void setAutoSkipIdle(bool enabled);

    void setSplitCompareEnabled(bool enabled);
    void setSplitPosition(double pos);
    void setExposureEv(double v);
    void setBrightness(double v);
    void setContrast(double v);
    void setSaturation(double v);
    void setVibrance(double v);
    void setGamma(double v);
    void setTemperature(double v);
    void setTint(double v);
    void setShadows(double v);
    void setHighlights(double v);
    void setAcesToneMap(bool v);

    void setInputProfile(const QString& profile);
    void setSensitivityX(double v);
    void setSensitivityY(double v);
    void setDeadzone(double v);
    void setCurveExponent(double v);
    void setSmoothing(double v);
    void setAcceleration(double v);
    void setInvertY(bool v);

    Q_INVOKABLE void applyQualityPreset(const QString& presetId);
    Q_INVOKABLE void applyColorPreset(const QString& presetId);
    Q_INVOKABLE void resetColorGrading();
    Q_INVOKABLE void refreshVideoDevices();
    Q_INVOKABLE void pairPs5(const QString& pin8Digits);
    Q_INVOKABLE void connectPs5();
    Q_INVOKABLE void disconnectPs5();
    Q_INVOKABLE void forgetPs5();
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void saveSettings();
    Q_INVOKABLE void loadSettings();
    Q_INVOKABLE void resetAllSettings();
    Q_INVOKABLE double estimatedFrameTimeMs() const;
    Q_INVOKABLE bool isSmooth60() const;

signals:
    void languageChanged();
    void sourceKindChanged();
    void displayChanged();
    void videoDevicesChanged();
    void pipelineChanged();
    void colorChanged();
    void inputChanged();
    void ps5Changed();
    void updateStatusChanged();
    void toastRequested(const QString& message, const QString& kind);

private:
    void markColorCustom();
    QString trText(const QString& en, const QString& de) const;

    gpu::GpuInfo gpuInfo_;
    updater::GitHubUpdater updater_;
    QNetworkAccessManager networkManager_;
    QMediaDevices mediaDevices_;
    QStringList videoDevices_;
    QList<QByteArray> videoDeviceIds_;
    int selectedVideoDeviceIndex_ = 0;

    QString language_ = QStringLiteral("en");
    QString sourceKind_ = QStringLiteral("local_pc");
    bool showHudOverlay_ = false;
    bool fullscreenMode_ = false;
    int captureFps_ = 30;
    QString captureQuality_ = QStringLiteral("hd");

    QString qualityPreset_ = QStringLiteral("balanced");
    bool frameGenEnabled_ = true;
    QString frameGenMode_ = QStringLiteral("smooth");
    QString upscalerMode_ = QStringLiteral("sharp");
    int targetFps_ = 60;
    int internalHeight_ = 900;
    double sharpness_ = 0.35;
    bool autoSkipIdle_ = true;

    QString activeColorPreset_ = QStringLiteral("neutral");
    bool splitCompareEnabled_ = false;
    double splitPosition_ = 0.50;
    pipeline::ColorGradingParams color_{};

    QString inputProfile_ = QStringLiteral("foot");
    input::MouseTranslationConfig kmCfg_{};

    sources::ChiakiRemotePlaySource ps5_;
    pipeline::FfmpegVideoDecoder ps5Decoder_;
    std::mutex ps5FrameCbMutex_;
    std::function<void(QImage)> ps5FrameCb_;
    QString ps5Host_;
    QString ps5AccountId_;
    QString ps5RegistKeyHex_;
    QString ps5MorningHex_;
    QString ps5Status_;

    QString updateStatus_;
};

} // namespace scamscaler::app

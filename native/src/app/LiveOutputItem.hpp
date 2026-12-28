#pragma once
#include <QQuickItem>
#include <QImage>
#include <QPointer>
#include <QByteArray>
#include <QCamera>
#include <QMediaCaptureSession>
#include <QVideoSink>
#include <QVideoFrame>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include "app/BackendBridge.hpp"

namespace scamscaler::app {

/**
 * High-performance, flicker-free GPU-textured video output item.
 *
 * Video sources (all standard APIs, zero reinvented wheels):
 *  - local_pc: Microsoft DXGI Desktop Duplication + D3D11 Compute (color_grade.hlsl + fsr1_rcas.hlsl),
 *              with automatic Win32 GDI BitBlt fallback (no CAPTUREBLT -> zero cursor flicker).
 *  - hdmi:     Qt 6 Multimedia (QCamera + QMediaCaptureSession + QVideoSink) processed by the same D3D11 GPU pipeline.
 *  - ps5:      Reserved for libchiaki (chiaki-ng) when built with SCAMSCALER_HAS_CHIAKI.
 *
 * Always preserves aspect ratio (strict letterboxing, never crops edges).
 */
class LiveOutputItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(scamscaler::app::BackendBridge* bridge READ bridge WRITE setBridge NOTIFY bridgeChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit LiveOutputItem(QQuickItem* parent = nullptr);
    ~LiveOutputItem() override;

    BackendBridge* bridge() const { return backend_.data(); }
    void setBridge(BackendBridge* bridge);

    bool active() const { return active_; }
    void setActive(bool active);

    bool hasFrame() const { return hasFrame_; }

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;

signals:
    void bridgeChanged();
    void activeChanged();
    void hasFrameChanged();

private:
    struct WorkerParams {
        QString sourceKind;
        bool shouldCapture = false;
        int captureFps = 30;
        bool fullHdCapture = true;
        bool splitCompare = false;
        double splitPos = 0.5;
        double sharpness = 0.0;
        QString upscalerMode;
        pipeline::ColorGradingParams color{};
    };

    void syncParamsToWorker();
    void updateCameraState();
    void stopCamera();
    void onCameraVideoFrame(const QVideoFrame& frame);
    void startWorker();
    void stopWorker();
    void workerLoop();
    static QImage processFrameCpuFallback(const QImage& raw, const WorkerParams& wp);

    QPointer<BackendBridge> backend_;
    bool active_ = true;
    bool hasFrame_ = false;

    // Qt Multimedia HDMI Capture Card (GUI thread)
    std::unique_ptr<QCamera> camera_;
    std::unique_ptr<QMediaCaptureSession> captureSession_;
    std::unique_ptr<QVideoSink> videoSink_;
    QByteArray activeCameraId_;

    // Background capture & GPU processing worker
    std::atomic<bool> stopRequested_{false};
    std::thread worker_;
    std::mutex paramMutex_;
    std::condition_variable paramCv_;
    WorkerParams params_{};
    bool paramsDirty_ = true;

    // Latest raw frame from QCamera (overwrites stale frame for lowest latency)
    std::mutex camFrameMutex_;
    QImage latestCamFrame_;
    bool camFrameDirty_ = false;

    // Processed frame ready for Qt Scene Graph texture upload
    std::mutex frameMutex_;
    QImage pendingFrame_;
    bool frameDirty_ = false;
};

} // namespace scamscaler::app

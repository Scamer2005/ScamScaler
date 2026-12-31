#pragma once
#include <QQuickItem>
#include <QImage>
#include <QPointer>
#include <QByteArray>
#include <QCamera>
#include <QMediaCaptureSession>
#include <QVideoSink>
#include <QVideoFrame>
#include <QTimer>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include "app/BackendBridge.hpp"
#include "input/Ps5InputMapper.hpp"

namespace scamscaler::app {

/**
 * High-performance, flicker-free GPU-textured video output item.
 *
 * Video sources (all standard APIs, zero reinvented wheels):
 *  - local_pc: Microsoft DXGI Desktop Duplication + D3D11 Compute (color_grade.hlsl + fsr1_rcas.hlsl),
 *              with automatic Win32 GDI BitBlt fallback (no CAPTUREBLT -> zero cursor flicker).
 *  - hdmi:     Qt 6 Multimedia (QCamera + QMediaCaptureSession + QVideoSink) processed by the same D3D11 GPU pipeline.
 *  - ps5:      chiaki-ng (libchiaki) -> FFmpeg D3D11VA decoder -> same D3D11 GPU pipeline,
 *              with direct keyboard/mouse -> DualSense return channel (no ViGEmBus driver needed).
 *
 * Optional RIFE Vulkan Frame Generation (nihui/rife-ncnn-vulkan) runs inside the worker loop
 * when ncnn + models/rife-v4.6 are present, with automatic PipelineSupervisor overload protection.
 *
 * Always preserves aspect ratio (strict letterboxing, never crops edges).
 */
class LiveOutputItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(scamscaler::app::BackendBridge* bridge READ bridge WRITE setBridge NOTIFY bridgeChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)
    Q_PROPERTY(bool ps5InputCaptured READ ps5InputCaptured WRITE setPs5InputCaptured NOTIFY ps5InputCapturedChanged)

public:
    explicit LiveOutputItem(QQuickItem* parent = nullptr);
    ~LiveOutputItem() override;

    BackendBridge* bridge() const { return backend_.data(); }
    void setBridge(BackendBridge* bridge);

    bool active() const { return active_; }
    void setActive(bool active);

    bool hasFrame() const { return hasFrame_; }

    bool ps5InputCaptured() const { return ps5InputCaptured_; }
    void setPs5InputCaptured(bool captured);

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

signals:
    void bridgeChanged();
    void activeChanged();
    void hasFrameChanged();
    void ps5InputCapturedChanged();

private:
    struct WorkerParams {
        QString sourceKind;
        bool shouldCapture = false;
        int captureFps = 30;
        bool fullHdCapture = true;
        bool frameGenEnabled = false;
        int internalHeight = 900;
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
    void onPs5DecodedFrame(QImage frame);
    void pushProcessedFrame(QImage frame, bool& hadFrame);
    void sendPs5InputIfChanged();
    void startWorker();
    void stopWorker();
    void workerLoop();
    static QImage processFrameCpuFallback(const QImage& raw, const WorkerParams& wp);

    QPointer<BackendBridge> backend_;
    bool active_ = true;
    bool hasFrame_ = false;
    bool ps5InputCaptured_ = false;

    // PS5 Remote Play keyboard/mouse -> DualSense return channel (GUI thread)
    input::Ps5InputMapper ps5Input_;
    input::Ps5ControllerState lastSentPs5State_{};
    QPointF lastMousePos_{};
    bool hasLastMousePos_ = false;
    QTimer mouseIdleTimer_;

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

    // Latest decoded frame from PS5 Remote Play (overwrites stale frame for lowest latency)
    std::mutex ps5FrameMutex_;
    QImage latestPs5Frame_;
    bool ps5FrameDirty_ = false;

    // Processed frame ready for Qt Scene Graph texture upload
    std::mutex frameMutex_;
    QImage pendingFrame_;
    bool frameDirty_ = false;
};

} // namespace scamscaler::app

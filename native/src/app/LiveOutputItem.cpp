#include "app/LiveOutputItem.hpp"
#include "gpu/D3D11VideoProcessor.hpp"
#include "gpu/DxgiDesktopCapturer.hpp"
#include "pipeline/RifeVulkanEngine.hpp"
#include "pipeline/PipelineSupervisor.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSGSimpleTextureNode>
#include <QQuickWindow>
#include <QMetaObject>
#include <QMediaDevices>
#include <QCameraDevice>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace scamscaler::app {

namespace {

bool isColorNeutral(const pipeline::ColorGradingParams& p) {
    return std::fabs(p.exposureEv) < 0.005f
        && std::fabs(p.brightness) < 0.005f
        && std::fabs(p.contrast - 1.0f) < 0.005f
        && std::fabs(p.saturation - 1.0f) < 0.005f
        && std::fabs(p.vibrance) < 0.005f
        && std::fabs(p.gamma - 1.0f) < 0.005f
        && std::fabs(p.temperature) < 0.005f
        && std::fabs(p.tint) < 0.005f
        && std::fabs(p.shadows) < 0.005f
        && std::fabs(p.highlights) < 0.005f
        && !p.acesToneMap;
}

std::string findRifeModelDir() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/models/rife-v4.6"),
        appDir + QStringLiteral("/../resources/models/rife-v4.6"),
        QStringLiteral("models/rife-v4.6"),
        QStringLiteral("resources/models/rife-v4.6"),
    };
    for (const QString& dir : candidates) {
        if (QDir(dir).exists(QStringLiteral("flownet.param")) && QDir(dir).exists(QStringLiteral("flownet.bin"))) {
            return dir.toStdString();
        }
    }
    return {};
}

void packRgb24(const QImage& img, std::vector<std::uint8_t>& out) {
    const int w = img.width();
    const int h = img.height();
    const std::size_t rowBytes = static_cast<std::size_t>(w) * 3;
    out.resize(rowBytes * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        std::memcpy(out.data() + static_cast<std::size_t>(y) * rowBytes, img.constScanLine(y), rowBytes);
    }
}

void unpackRgb24(const std::vector<std::uint8_t>& src, QImage& img) {
    const int w = img.width();
    const int h = img.height();
    const std::size_t rowBytes = static_cast<std::size_t>(w) * 3;
    for (int y = 0; y < h; ++y) {
        std::memcpy(img.scanLine(y), src.data() + static_cast<std::size_t>(y) * rowBytes, rowBytes);
    }
}

input::Ps5InputMapper::KeyCode mapQtKey(int qtKey) noexcept {
    using K = input::Ps5InputMapper::KeyCode;
    switch (qtKey) {
    case Qt::Key_W:         return K::W;
    case Qt::Key_A:         return K::A;
    case Qt::Key_S:         return K::S;
    case Qt::Key_D:         return K::D;
    case Qt::Key_Space:     return K::Space;
    case Qt::Key_C:         return K::C;
    case Qt::Key_Control:   return K::Ctrl;
    case Qt::Key_R:         return K::R;
    case Qt::Key_E:         return K::E;
    case Qt::Key_Q:         return K::Q;
    case Qt::Key_G:         return K::G;
    case Qt::Key_Shift:     return K::Shift;
    case Qt::Key_V:         return K::V;
    case Qt::Key_Up:        return K::Up;
    case Qt::Key_Down:      return K::Down;
    case Qt::Key_Left:      return K::Left;
    case Qt::Key_Right:     return K::Right;
    case Qt::Key_Tab:       return K::Tab;
    case Qt::Key_Return:
    case Qt::Key_Enter:     return K::Enter;
    case Qt::Key_Backspace: return K::Backspace;
    case Qt::Key_F1:        return K::F1;
    default:                return K::Unknown;
    }
}

#ifdef _WIN32
// Safe Win32 GDI fallback used only if DXGI Desktop Duplication is temporarily unavailable
// (e.g. UAC prompt, RDP session, or driver reset). Never sets CAPTUREBLT so cursor never flickers.
class Win32ScreenCapturer {
public:
    ~Win32ScreenCapturer() { release(); }

    QImage grab(bool fullHd) {
        const int srcW = GetSystemMetrics(SM_CXSCREEN);
        const int srcH = GetSystemMetrics(SM_CYSCREEN);
        if (srcW <= 0 || srcH <= 0) return {};

        const int maxW = fullHd ? 1920 : 1280;
        const int maxH = fullHd ? 1080 : 720;
        int dstW = srcW;
        int dstH = srcH;
        if (srcW > maxW || srcH > maxH) {
            const double scale = std::min(static_cast<double>(maxW) / srcW, static_cast<double>(maxH) / srcH);
            dstW = std::max(1, static_cast<int>(std::lround(srcW * scale)));
            dstH = std::max(1, static_cast<int>(std::lround(srcH * scale)));
        }

        if (!ensureBuffers(dstW, dstH)) return {};

        HDC screenDc = GetDC(nullptr);
        if (!screenDc) return {};

        if (dstW == srcW && dstH == srcH) {
            BitBlt(memDc_, 0, 0, dstW, dstH, screenDc, 0, 0, SRCCOPY);
        } else {
            SetStretchBltMode(memDc_, HALFTONE);
            SetBrushOrgEx(memDc_, 0, 0, nullptr);
            StretchBlt(memDc_, 0, 0, dstW, dstH, screenDc, 0, 0, srcW, srcH, SRCCOPY);
        }
        ReleaseDC(nullptr, screenDc);

        QImage frame(dstW, dstH, QImage::Format_RGB32);
        const std::size_t rowBytes = static_cast<std::size_t>(dstW) * 4;
        for (int y = 0; y < dstH; ++y) {
            std::memcpy(frame.scanLine(y),
                        static_cast<const std::uint8_t*>(bits_) + static_cast<std::size_t>(y) * rowBytes,
                        rowBytes);
        }
        return frame;
    }

private:
    bool ensureBuffers(int w, int h) {
        if (memDc_ && dib_ && bits_ && width_ == w && height_ == h) return true;
        release();
        HDC screenDc = GetDC(nullptr);
        if (!screenDc) return false;
        memDc_ = CreateCompatibleDC(screenDc);
        ReleaseDC(nullptr, screenDc);
        if (!memDc_) return false;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        dib_ = CreateDIBSection(memDc_, &bmi, DIB_RGB_COLORS, &bits_, nullptr, 0);
        if (!dib_ || !bits_) {
            release();
            return false;
        }
        oldObj_ = SelectObject(memDc_, dib_);
        width_ = w;
        height_ = h;
        return true;
    }

    void release() {
        if (memDc_ && oldObj_) {
            SelectObject(memDc_, oldObj_);
            oldObj_ = nullptr;
        }
        if (dib_) {
            DeleteObject(dib_);
            dib_ = nullptr;
        }
        if (memDc_) {
            DeleteDC(memDc_);
            memDc_ = nullptr;
        }
        bits_ = nullptr;
        width_ = 0;
        height_ = 0;
    }

    HDC memDc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldObj_ = nullptr;
    void* bits_ = nullptr;
    int width_ = 0;
    int height_ = 0;
};
#endif

} // namespace

LiveOutputItem::LiveOutputItem(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    mouseIdleTimer_.setSingleShot(true);
    mouseIdleTimer_.setInterval(45);
    connect(&mouseIdleTimer_, &QTimer::timeout, this, [this]() {
        if (!ps5InputCaptured_) return;
        ps5Input_.clearRightStick();
        sendPs5InputIfChanged();
    });
    startWorker();
}

LiveOutputItem::~LiveOutputItem() {
    if (backend_) {
        backend_->setPs5FrameCallback(nullptr);
    }
    stopCamera();
    stopWorker();
}

void LiveOutputItem::setBridge(BackendBridge* bridge) {
    if (backend_.data() == bridge) return;
    if (backend_) {
        backend_->setPs5FrameCallback(nullptr);
        disconnect(backend_.data(), nullptr, this, nullptr);
    }
    setPs5InputCaptured(false);
    backend_ = bridge;
    if (backend_) {
        backend_->setPs5FrameCallback([this](QImage frame) {
            onPs5DecodedFrame(std::move(frame));
        });
        connect(backend_.data(), &BackendBridge::sourceKindChanged,   this, [this]() {
            if (backend_->sourceKind() != QStringLiteral("ps5")) {
                setPs5InputCaptured(false);
                std::scoped_lock plk(ps5FrameMutex_);
                latestPs5Frame_ = {};
                ps5FrameDirty_ = false;
            }
            updateCameraState();
            syncParamsToWorker();
        });
        connect(backend_.data(), &BackendBridge::ps5Changed,          this, [this]() {
            if (!backend_->ps5Connected()) {
                setPs5InputCaptured(false);
            }
            syncParamsToWorker();
        });
        connect(backend_.data(), &BackendBridge::videoDevicesChanged, this, [this]() {
            updateCameraState();
            syncParamsToWorker();
        });
        connect(backend_.data(), &BackendBridge::colorChanged,        this, &LiveOutputItem::syncParamsToWorker);
        connect(backend_.data(), &BackendBridge::pipelineChanged,     this, &LiveOutputItem::syncParamsToWorker);
        connect(backend_.data(), &BackendBridge::displayChanged,      this, &LiveOutputItem::syncParamsToWorker);
        updateCameraState();
        syncParamsToWorker();
    } else {
        stopCamera();
    }
    emit bridgeChanged();
}

void LiveOutputItem::setActive(bool active) {
    if (active_ == active) return;
    active_ = active;
    if (!active_) setPs5InputCaptured(false);
    updateCameraState();
    syncParamsToWorker();
    emit activeChanged();
}

void LiveOutputItem::setPs5InputCaptured(bool captured) {
    if (captured && (!backend_ || backend_->sourceKind() != QStringLiteral("ps5") || !backend_->ps5Connected())) {
        captured = false;
    }
    if (ps5InputCaptured_ == captured) return;
    ps5InputCaptured_ = captured;
    hasLastMousePos_ = false;
    mouseIdleTimer_.stop();
    if (ps5InputCaptured_) {
        forceActiveFocus();
    } else {
        ps5Input_.reset();
        sendPs5InputIfChanged();
    }
    emit ps5InputCapturedChanged();
}

void LiveOutputItem::updateCameraState() {
    const bool wantHdmi = active_ && backend_ && backend_->sourceKind() == QStringLiteral("hdmi");
    if (!wantHdmi) {
        stopCamera();
        return;
    }

    const QByteArray targetId = backend_->selectedVideoDeviceId();
    if (targetId.isEmpty()) {
        stopCamera();
        return;
    }

    if (camera_ && activeCameraId_ == targetId) {
        if (!camera_->isActive()) camera_->start();
        return;
    }

    stopCamera();

    const auto devices = QMediaDevices::videoInputs();
    QCameraDevice chosen;
    bool found = false;
    for (const auto& dev : devices) {
        if (dev.id() == targetId) {
            chosen = dev;
            found = true;
            break;
        }
    }
    if (!found) return;

    videoSink_ = std::make_unique<QVideoSink>();
    connect(videoSink_.get(), &QVideoSink::videoFrameChanged, this, &LiveOutputItem::onCameraVideoFrame);

    camera_ = std::make_unique<QCamera>(chosen);
    captureSession_ = std::make_unique<QMediaCaptureSession>();
    captureSession_->setCamera(camera_.get());
    captureSession_->setVideoSink(videoSink_.get());
    activeCameraId_ = targetId;
    camera_->start();
}

void LiveOutputItem::stopCamera() {
    if (camera_) {
        camera_->stop();
    }
    if (captureSession_) {
        captureSession_->setVideoSink(nullptr);
        captureSession_->setCamera(nullptr);
    }
    captureSession_.reset();
    camera_.reset();
    videoSink_.reset();
    activeCameraId_.clear();

    std::scoped_lock lk(camFrameMutex_);
    latestCamFrame_ = {};
    camFrameDirty_ = false;
}

void LiveOutputItem::onCameraVideoFrame(const QVideoFrame& frame) {
    if (!frame.isValid()) return;
    QImage img = frame.toImage();
    if (img.isNull()) return;
    {
        std::scoped_lock lk(camFrameMutex_);
        latestCamFrame_ = std::move(img);
        camFrameDirty_ = true;
    }
    paramCv_.notify_one();
}

void LiveOutputItem::onPs5DecodedFrame(QImage frame) {
    if (frame.isNull()) return;
    {
        std::scoped_lock lk(ps5FrameMutex_);
        latestPs5Frame_ = std::move(frame);
        ps5FrameDirty_ = true;
    }
    paramCv_.notify_one();
}

void LiveOutputItem::sendPs5InputIfChanged() {
    if (!backend_) return;
    const auto next = ps5Input_.currentState();
    if (next == lastSentPs5State_) return;
    lastSentPs5State_ = next;
    backend_->sendPs5ControllerState(next);
}

void LiveOutputItem::keyPressEvent(QKeyEvent* event) {
    if (!ps5InputCaptured_ || !event || event->isAutoRepeat()) {
        QQuickItem::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_F8) {
        setPs5InputCaptured(false);
        event->accept();
        return;
    }
    const auto mapped = mapQtKey(event->key());
    if (mapped != input::Ps5InputMapper::KeyCode::Unknown) {
        ps5Input_.setKeyDown(mapped, true);
        sendPs5InputIfChanged();
        event->accept();
        return;
    }
    QQuickItem::keyPressEvent(event);
}

void LiveOutputItem::keyReleaseEvent(QKeyEvent* event) {
    if (!ps5InputCaptured_ || !event || event->isAutoRepeat()) {
        QQuickItem::keyReleaseEvent(event);
        return;
    }
    const auto mapped = mapQtKey(event->key());
    if (mapped != input::Ps5InputMapper::KeyCode::Unknown) {
        ps5Input_.setKeyDown(mapped, false);
        sendPs5InputIfChanged();
        event->accept();
        return;
    }
    QQuickItem::keyReleaseEvent(event);
}

void LiveOutputItem::mousePressEvent(QMouseEvent* event) {
    if (!event) return;
    if (!ps5InputCaptured_) {
        if (backend_ && backend_->sourceKind() == QStringLiteral("ps5") && backend_->ps5Connected()) {
            setPs5InputCaptured(true);
            lastMousePos_ = event->position();
            hasLastMousePos_ = true;
            event->accept();
            return;
        }
        QQuickItem::mousePressEvent(event);
        return;
    }
    ps5Input_.setMouseButtons(event->buttons().testFlag(Qt::LeftButton),
                              event->buttons().testFlag(Qt::RightButton));
    sendPs5InputIfChanged();
    event->accept();
}

void LiveOutputItem::mouseReleaseEvent(QMouseEvent* event) {
    if (!ps5InputCaptured_ || !event) {
        QQuickItem::mouseReleaseEvent(event);
        return;
    }
    ps5Input_.setMouseButtons(event->buttons().testFlag(Qt::LeftButton),
                              event->buttons().testFlag(Qt::RightButton));
    sendPs5InputIfChanged();
    event->accept();
}

void LiveOutputItem::hoverMoveEvent(QHoverEvent* event) {
    if (!ps5InputCaptured_ || !event || !backend_) {
        QQuickItem::hoverMoveEvent(event);
        return;
    }
    const QPointF cur = event->position();
    if (hasLastMousePos_) {
        const float dx = static_cast<float>(cur.x() - lastMousePos_.x());
        const float dy = static_cast<float>(cur.y() - lastMousePos_.y());
        if (std::fabs(dx) > 0.01f || std::fabs(dy) > 0.01f) {
            ps5Input_.applyMouseDelta(dx, dy, backend_->currentMouseConfig());
            sendPs5InputIfChanged();
            mouseIdleTimer_.start();
        }
    }
    lastMousePos_ = cur;
    hasLastMousePos_ = true;
    event->accept();
}

void LiveOutputItem::focusOutEvent(QFocusEvent* event) {
    if (ps5InputCaptured_) {
        setPs5InputCaptured(false);
    }
    QQuickItem::focusOutEvent(event);
}

void LiveOutputItem::syncParamsToWorker() {
    {
        std::scoped_lock lock(paramMutex_);
        if (backend_) {
            params_.sourceKind = backend_->sourceKind();
            params_.shouldCapture = active_ && (params_.sourceKind == QStringLiteral("local_pc")
                                             || params_.sourceKind == QStringLiteral("hdmi")
                                             || params_.sourceKind == QStringLiteral("ps5"));
            params_.captureFps = std::clamp(backend_->captureFps(), 15, 60);
            params_.fullHdCapture = backend_->captureQuality() == QStringLiteral("fhd");
            params_.frameGenEnabled = backend_->frameGenEnabled();
            params_.internalHeight = backend_->internalHeight();
            params_.splitCompare = backend_->splitCompareEnabled();
            params_.splitPos = std::clamp(backend_->splitPosition(), 0.05, 0.95);
            params_.sharpness = backend_->sharpness();
            params_.upscalerMode = backend_->upscalerMode();
            params_.color = backend_->currentColorParams();
        } else {
            params_.shouldCapture = false;
            params_.sourceKind.clear();
        }
        paramsDirty_ = true;
    }
    paramCv_.notify_one();
}

void LiveOutputItem::startWorker() {
    stopRequested_.store(false);
    worker_ = std::thread([this]() { workerLoop(); });
}

void LiveOutputItem::stopWorker() {
    stopRequested_.store(true);
    paramCv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

QImage LiveOutputItem::processFrameCpuFallback(const QImage& raw, const WorkerParams& wp) {
    if (raw.isNull()) return {};

    QImage input = (raw.format() == QImage::Format_RGB32) ? raw : raw.convertToFormat(QImage::Format_RGB32);
    const bool neutralColor = isColorNeutral(wp.color);
    const bool upscalerOn = wp.upscalerMode != QStringLiteral("off");
    const bool isSoftMode = wp.upscalerMode == QStringLiteral("soft");
    const bool isCrispMode = wp.upscalerMode == QStringLiteral("crisp");
    const bool applyFilter = upscalerOn && (isSoftMode || wp.sharpness > 0.04);

    if (neutralColor && !applyFilter && !wp.splitCompare) {
        return input;
    }

    const int w = input.width();
    const int h = input.height();
    const int splitX = wp.splitCompare ? std::clamp(static_cast<int>(std::lround(w * wp.splitPos)), 2, std::max(2, w - 2)) : -1;

    QImage graded;
    if (!neutralColor) {
        graded = QImage(w, h, QImage::Format_RGB32);
        std::array<std::uint8_t, 256> lutR{};
        std::array<std::uint8_t, 256> lutG{};
        std::array<std::uint8_t, 256> lutB{};
        pipeline::ColorGradingParams toneOnly = wp.color;
        toneOnly.saturation = 1.0f;
        toneOnly.vibrance = 0.0f;

        for (int i = 0; i < 256; ++i) {
            const float v = static_cast<float>(i) / 255.0f;
            const pipeline::Rgb rRes = pipeline::applyColorGradePixel({v, 0.5f, 0.5f}, toneOnly);
            const pipeline::Rgb gRes = pipeline::applyColorGradePixel({0.5f, v, 0.5f}, toneOnly);
            const pipeline::Rgb bRes = pipeline::applyColorGradePixel({0.5f, 0.5f, v}, toneOnly);
            lutR[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(rRes.r * 255.0f)), 0, 255));
            lutG[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(gRes.g * 255.0f)), 0, 255));
            lutB[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(bRes.b * 255.0f)), 0, 255));
        }

        const int satScale = static_cast<int>(std::lround(std::clamp(wp.color.saturation, 0.0f, 2.5f) * 256.0f));
        const int vibScale = static_cast<int>(std::lround(std::clamp(wp.color.vibrance, -1.0f, 1.0f) * 128.0f));
        const bool doSat = (satScale != 256) || (vibScale != 0);

        for (int y = 0; y < h; ++y) {
            const QRgb* inRow = reinterpret_cast<const QRgb*>(input.constScanLine(y));
            QRgb* outRow = reinterpret_cast<QRgb*>(graded.scanLine(y));
            const int startX = (splitX > 0) ? splitX : 0;

            if (splitX > 0) {
                std::memcpy(outRow, inRow, static_cast<std::size_t>(splitX) * sizeof(QRgb));
            }

            for (int x = startX; x < w; ++x) {
                const QRgb px = inRow[x];
                int r = static_cast<int>(lutR[static_cast<std::size_t>(qRed(px))]);
                int g = static_cast<int>(lutG[static_cast<std::size_t>(qGreen(px))]);
                int b = static_cast<int>(lutB[static_cast<std::size_t>(qBlue(px))]);

                if (doSat) {
                    const int luma = (54 * r + 183 * g + 19 * b) >> 8;
                    int effSat = satScale;
                    if (vibScale != 0) {
                        const int maxC = std::max({r, g, b});
                        const int minC = std::min({r, g, b});
                        effSat += (vibScale * (255 - (maxC - minC))) >> 8;
                        if (effSat < 0) effSat = 0;
                    }
                    r = std::clamp(luma + (((r - luma) * effSat) >> 8), 0, 255);
                    g = std::clamp(luma + (((g - luma) * effSat) >> 8), 0, 255);
                    b = std::clamp(luma + (((b - luma) * effSat) >> 8), 0, 255);
                }
                outRow[x] = qRgb(r, g, b);
            }
        }
    }

    const QImage& src = neutralColor ? input : graded;
    QImage out;
    if (applyFilter && w > 4 && h > 4) {
        out = QImage(w, h, QImage::Format_RGB32);
        const int amountQ8 = isSoftMode
            ? -static_cast<int>(std::lround(std::clamp(0.28 + wp.sharpness * 0.42, 0.15, 0.85) * 128.0))
            : static_cast<int>(std::lround(std::clamp(wp.sharpness, 0.0, 1.0) * (isCrispMode ? 235.0 : 145.0)));
        const int startX = (splitX > 1) ? splitX : 1;

        std::memcpy(out.scanLine(0), src.constScanLine(0), static_cast<std::size_t>(w) * sizeof(QRgb));
        std::memcpy(out.scanLine(h - 1), src.constScanLine(h - 1), static_cast<std::size_t>(w) * sizeof(QRgb));

        for (int y = 1; y < h - 1; ++y) {
            const QRgb* prevRow = reinterpret_cast<const QRgb*>(src.constScanLine(y - 1));
            const QRgb* curRow  = reinterpret_cast<const QRgb*>(src.constScanLine(y));
            const QRgb* nextRow = reinterpret_cast<const QRgb*>(src.constScanLine(y + 1));
            QRgb* dstRow = reinterpret_cast<QRgb*>(out.scanLine(y));

            if (startX > 0) {
                std::memcpy(dstRow, curRow, static_cast<std::size_t>(startX) * sizeof(QRgb));
            }
            dstRow[w - 1] = curRow[w - 1];

            for (int x = startX; x < w - 1; ++x) {
                const QRgb c = curRow[x];
                const int cr = qRed(c), cg = qGreen(c), cb = qBlue(c);
                const int avgR = (qRed(curRow[x - 1]) + qRed(curRow[x + 1]) + qRed(prevRow[x]) + qRed(nextRow[x])) >> 2;
                const int avgG = (qGreen(curRow[x - 1]) + qGreen(curRow[x + 1]) + qGreen(prevRow[x]) + qGreen(nextRow[x])) >> 2;
                const int avgB = (qBlue(curRow[x - 1]) + qBlue(curRow[x + 1]) + qBlue(prevRow[x]) + qBlue(nextRow[x])) >> 2;
                dstRow[x] = qRgb(
                    std::clamp(cr + (((cr - avgR) * amountQ8) >> 8), 0, 255),
                    std::clamp(cg + (((cg - avgG) * amountQ8) >> 8), 0, 255),
                    std::clamp(cb + (((cb - avgB) * amountQ8) >> 8), 0, 255)
                );
            }
        }
    } else {
        out = neutralColor ? input.copy() : std::move(graded);
    }

    if (splitX > 0) {
        const QRgb divider = qRgb(16, 185, 129);
        for (int y = 0; y < h; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
            row[splitX - 1] = divider;
            row[splitX] = divider;
            if (splitX + 1 < w) row[splitX + 1] = divider;
        }
    }
    return out;
}

void LiveOutputItem::pushProcessedFrame(QImage frame, bool& hadFrame) {
    if (frame.isNull()) return;
    {
        std::scoped_lock flock(frameMutex_);
        pendingFrame_ = std::move(frame);
        frameDirty_ = true;
    }
    const bool notifyHasFrame = !hadFrame;
    hadFrame = true;
    QMetaObject::invokeMethod(this, [this, notifyHasFrame]() {
        if (notifyHasFrame && !hasFrame_) {
            hasFrame_ = true;
            emit hasFrameChanged();
        }
        update();
    }, Qt::QueuedConnection);
}

void LiveOutputItem::workerLoop() {
#ifdef _WIN32
    gpu::D3D11VideoProcessor gpuProc;
    gpu::DxgiDesktopCapturer dxgiCap;
    Win32ScreenCapturer gdiCap;

    const bool gpuReady = gpuProc.initialize();
    bool dxgiReady = gpuReady && dxgiCap.initialize(gpuProc.device());
    Microsoft::WRL::ComPtr<ID3D11Texture2D> lastDxgiTex;
    UINT lastDxgiW = 0, lastDxgiH = 0;
    auto lastDxgiRetry = std::chrono::steady_clock::now();
#endif
    pipeline::RifeVulkanEngine rife;
    pipeline::PipelineSupervisor supervisor;
    bool rifeTriedInit = false;
    auto rifeCooldownUntil = std::chrono::steady_clock::time_point{};
    int prevRifeW = 0;
    int prevRifeH = 0;
    std::vector<std::uint8_t> rifePrevBuf;
    std::vector<std::uint8_t> rifeCurBuf;
    std::vector<std::uint8_t> rifeMidBuf;

    bool hadFrame = false;
    QString prevSource;

    while (!stopRequested_.load()) {
        WorkerParams wp;
        bool settingsChanged = false;
        {
            std::unique_lock lock(paramMutex_);
            if (!params_.shouldCapture) {
                if (hadFrame) {
                    hadFrame = false;
                    {
                        std::scoped_lock flock(frameMutex_);
                        pendingFrame_ = {};
                        frameDirty_ = true;
                    }
                    QMetaObject::invokeMethod(this, [this]() {
                        if (hasFrame_) {
                            hasFrame_ = false;
                            emit hasFrameChanged();
                        }
                        update();
                    }, Qt::QueuedConnection);
                }
                paramCv_.wait(lock, [this]() { return stopRequested_.load() || params_.shouldCapture; });
                if (stopRequested_.load()) break;
            }
            wp = params_;
            settingsChanged = paramsDirty_;
            paramsDirty_ = false;
        }

        if (wp.sourceKind != prevSource) {
            prevSource = wp.sourceKind;
            rifePrevBuf.clear();
            prevRifeW = 0;
            prevRifeH = 0;
            if (hadFrame) {
                hadFrame = false;
                {
                    std::scoped_lock flock(frameMutex_);
                    pendingFrame_ = {};
                    frameDirty_ = true;
                }
                QMetaObject::invokeMethod(this, [this]() {
                    if (hasFrame_) {
                        hasFrame_ = false;
                        emit hasFrameChanged();
                    }
                    update();
                }, Qt::QueuedConnection);
            }
#ifdef _WIN32
            dxgiCap.release();
            dxgiReady = false;
            lastDxgiTex.Reset();
            lastDxgiW = lastDxgiH = 0;
            lastDxgiRetry = std::chrono::steady_clock::now() - std::chrono::seconds(10);
#endif
        }

        // Lazy one-time initialization of persistent RIFE Vulkan engine (never spawns CLI per frame)
        if (wp.frameGenEnabled && !rife.isReady() && !rifeTriedInit && pipeline::RifeVulkanEngine::isModuleAvailable()) {
            rifeTriedInit = true;
            const std::string modelDir = findRifeModelDir();
            if (!modelDir.empty()) {
                pipeline::RifeInitOptions opts{};
                opts.modelDir = modelDir;
                opts.internalHeight = wp.internalHeight;
                opts.internalWidth = wp.internalHeight <= 720 ? 1280 : (wp.internalHeight <= 900 ? 1600 : 1920);
                rife.initialize(opts);
            }
        }

        const auto frameStart = std::chrono::steady_clock::now();
        QImage processed;

        if (wp.sourceKind == QStringLiteral("ps5")) {
            QImage ps5Raw;
            {
                std::scoped_lock plk(ps5FrameMutex_);
                if (ps5FrameDirty_) {
                    ps5Raw = std::move(latestPs5Frame_);
                    ps5FrameDirty_ = false;
                }
            }
            if (!ps5Raw.isNull()) {
#ifdef _WIN32
                if (gpuReady) {
                    gpu::GpuProcessParams gp{};
                    gp.targetMaxW = wp.fullHdCapture ? 1920 : 1280;
                    gp.targetMaxH = wp.fullHdCapture ? 1080 : 720;
                    gp.splitCompare = wp.splitCompare;
                    gp.splitPos = wp.splitPos;
                    gp.sharpness = wp.sharpness;
                    gp.upscalerMode = wp.upscalerMode;
                    gp.color = wp.color;
                    processed = gpuProc.processCpuImage(ps5Raw, gp);
                }
#endif
                if (processed.isNull()) {
                    processed = processFrameCpuFallback(ps5Raw, wp);
                }
            }
        } else if (wp.sourceKind == QStringLiteral("hdmi")) {
            QImage camRaw;
            {
                std::scoped_lock clk(camFrameMutex_);
                if (camFrameDirty_) {
                    camRaw = std::move(latestCamFrame_);
                    camFrameDirty_ = false;
                }
            }
            if (!camRaw.isNull()) {
#ifdef _WIN32
                if (gpuReady) {
                    gpu::GpuProcessParams gp{};
                    gp.targetMaxW = wp.fullHdCapture ? 1920 : 1280;
                    gp.targetMaxH = wp.fullHdCapture ? 1080 : 720;
                    gp.splitCompare = wp.splitCompare;
                    gp.splitPos = wp.splitPos;
                    gp.sharpness = wp.sharpness;
                    gp.upscalerMode = wp.upscalerMode;
                    gp.color = wp.color;
                    processed = gpuProc.processCpuImage(camRaw, gp);
                }
#endif
                if (processed.isNull()) {
                    processed = processFrameCpuFallback(camRaw, wp);
                }
            }
        } else if (wp.sourceKind == QStringLiteral("local_pc")) {
#ifdef _WIN32
            gpu::GpuProcessParams gp{};
            gp.targetMaxW = wp.fullHdCapture ? 1920 : 1280;
            gp.targetMaxH = wp.fullHdCapture ? 1080 : 720;
            gp.splitCompare = wp.splitCompare;
            gp.splitPos = wp.splitPos;
            gp.sharpness = wp.sharpness;
            gp.upscalerMode = wp.upscalerMode;
            gp.color = wp.color;

            if (!dxgiReady && gpuReady) {
                const auto now = std::chrono::steady_clock::now();
                if (now - lastDxgiRetry > std::chrono::seconds(3)) {
                    lastDxgiRetry = now;
                    dxgiReady = dxgiCap.initialize(gpuProc.device());
                }
            }

            if (dxgiReady) {
                Microsoft::WRL::ComPtr<ID3D11Texture2D> gpuTex;
                UINT fw = 0, fh = 0;
                const auto res = dxgiCap.acquireFrame(16, gpuTex, fw, fh);
                if (res == gpu::CaptureResult::NewFrame && gpuTex) {
                    lastDxgiTex = gpuTex;
                    lastDxgiW = fw;
                    lastDxgiH = fh;
                    processed = gpuProc.processGpuTexture(gpuTex.Get(), fw, fh, gp);
                } else if (res == gpu::CaptureResult::NoChange && settingsChanged && lastDxgiTex) {
                    processed = gpuProc.processGpuTexture(lastDxgiTex.Get(), lastDxgiW, lastDxgiH, gp);
                } else if (res == gpu::CaptureResult::NeedReinit || res == gpu::CaptureResult::Unavailable) {
                    dxgiCap.release();
                    lastDxgiTex.Reset();
                    dxgiReady = false;
                    lastDxgiRetry = std::chrono::steady_clock::now();
                }
            }

            if (!dxgiReady) {
                QImage raw = gdiCap.grab(wp.fullHdCapture);
                if (!raw.isNull()) {
                    if (gpuReady) {
                        processed = gpuProc.processCpuImage(raw, gp);
                    }
                    if (processed.isNull()) {
                        processed = processFrameCpuFallback(raw, wp);
                    }
                }
            }
#endif
        }

        const auto targetInterval = std::chrono::milliseconds(std::max(16, 1000 / std::max(15, wp.captureFps)));

        if (!processed.isNull()) {
            const auto now = std::chrono::steady_clock::now();
            const bool allowRife = wp.frameGenEnabled && rife.isReady() && now >= rifeCooldownUntil && !wp.splitCompare;
            if (allowRife) {
                QImage curRgb = processed.convertToFormat(QImage::Format_RGB888);
                const int w = curRgb.width();
                const int h = curRgb.height();
                packRgb24(curRgb, rifeCurBuf);
                if (!rifePrevBuf.empty() && prevRifeW == w && prevRifeH == h) {
                    const std::size_t bytes = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3;
                    if (rifeMidBuf.size() != bytes) rifeMidBuf.resize(bytes);

                    if (rife.interpolateRgb(rifePrevBuf.data(), rifeCurBuf.data(), rifeMidBuf.data(), w, h, 0.5f)) {
                        QImage midImg(w, h, QImage::Format_RGB888);
                        unpackRgb24(rifeMidBuf, midImg);
                        pushProcessedFrame(std::move(midImg), hadFrame);

                        pipeline::PipelineRuntimeConfig rcfg{};
                        rcfg.internalHeight = h;
                        const auto fb = supervisor.evaluateFrameBudget(rife.lastInferenceMs(), 0, rcfg);
                        if (fb.downgraded) {
                            rifeCooldownUntil = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                        }

                        const auto halfWait = targetInterval / 2;
                        if (halfWait.count() > 2 && !stopRequested_.load()) {
                            std::unique_lock lock(paramMutex_);
                            paramCv_.wait_for(lock, halfWait, [this]() { return stopRequested_.load() || !params_.shouldCapture; });
                        }
                    }
                }
                rifePrevBuf.swap(rifeCurBuf);
                prevRifeW = w;
                prevRifeH = h;
            } else {
                rifePrevBuf.clear();
                prevRifeW = 0;
                prevRifeH = 0;
            }

            pushProcessedFrame(std::move(processed), hadFrame);
        }

        const auto elapsed = std::chrono::steady_clock::now() - frameStart;
        if (elapsed < targetInterval) {
            std::unique_lock lock(paramMutex_);
            paramCv_.wait_for(lock, targetInterval - elapsed, [this]() {
                if (stopRequested_.load() || paramsDirty_ || !params_.shouldCapture) return true;
                {
                    std::scoped_lock clk(camFrameMutex_);
                    if (camFrameDirty_) return true;
                }
                std::scoped_lock plk(ps5FrameMutex_);
                return ps5FrameDirty_;
            });
        }
    }

    rife.shutdown();
}

QSGNode* LiveOutputItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGSimpleTextureNode*>(oldNode);
    QImage nextFrame;
    bool upload = false;
    {
        std::scoped_lock flock(frameMutex_);
        if (frameDirty_) {
            nextFrame = pendingFrame_;
            frameDirty_ = false;
            upload = true;
        }
    }

    if (!window()) return node;

    if (upload) {
        if (nextFrame.isNull()) {
            delete node;
            return nullptr;
        }
        if (!node) {
            node = new QSGSimpleTextureNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
        }
        node->setTexture(window()->createTextureFromImage(nextFrame, QQuickWindow::TextureIsOpaque));
    }

    if (!node || !node->texture()) return node;

    // Strict aspect-ratio letterboxing: NEVER crop left/right/top/bottom!
    const QSize texSize = node->texture()->textureSize();
    if (texSize.width() <= 0 || texSize.height() <= 0 || width() <= 0 || height() <= 0) {
        return node;
    }

    const qreal srcAspect = static_cast<qreal>(texSize.width()) / static_cast<qreal>(texSize.height());
    const qreal dstAspect = width() / height();
    QRectF targetRect;
    if (srcAspect > dstAspect) {
        const qreal fittedH = width() / srcAspect;
        targetRect = QRectF(0.0, (height() - fittedH) * 0.5, width(), fittedH);
    } else {
        const qreal fittedW = height() * srcAspect;
        targetRect = QRectF((width() - fittedW) * 0.5, 0.0, fittedW, height());
    }
    node->setRect(targetRect);
    return node;
}

} // namespace scamscaler::app

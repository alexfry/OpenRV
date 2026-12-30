//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//
// Vulkan/QRhi present surface for the image plane on Wayland.
// Embedded into the main RV window via QWidget::createWindowContainer so it is
// a subsurface (one tiled window), not a separate Hyprland client.
//******************************************************************************
#ifndef __rv_qt__VulkanPresentWidget__h__
#define __rv_qt__VulkanPresentWidget__h__

#include <RvCommon/PresentSurface.h>

#include <QWidget>
#include <QImage>
#include <QWindow>
#include <QSize>
#include <QString>
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

class QOpenGLContext;
class QLabel;

class QRhi;
class QRhiTexture;
class QRhiSampler;
class QRhiBuffer;
class QRhiShaderResourceBindings;
class QRhiGraphicsPipeline;
class QRhiSwapChain;
class QRhiRenderPassDescriptor;
class QTimer;

namespace Rv
{
    // Native QWindow that owns a Vulkan QRhi swapchain and draws uploaded frames.
    class VulkanPresentWindow : public QWindow
    {
        Q_OBJECT
    public:
        explicit VulkanPresentWindow();
        ~VulkanPresentWindow() override;

        // RV_HDR_PRESENT: pq | p3linear | srgblinear | p3extended
        enum class PresentMode
        {
            Pq = 0,         // HDR10 ST.2084 (default)
            P3Linear = 1,   // HDRExtendedDisplayP3Linear; buffer assumed PQ codes
            SrgbLinear = 2, // HDRExtendedSrgbLinear; buffer assumed PQ codes
            P3Extended = 3  // P3 linear surface; buffer is P3 + piecewise sRGB TF (macOS EDR)
        };

        void setFrame(QImage img);
        // Half-float RGBA16 (IEEE binary16, top-left origin) for p3extended EDR.
        // Matches the GL RGBA16F present FBO; half the bandwidth of float32.
        void setFrameHalf(int width, int height, std::vector<uint16_t> rgba16);
        void setHdrPresent(bool enabled);
        bool hdrPresent() const { return m_hdr; }
        PresentMode presentMode() const { return m_presentMode; }

        // Brightest value the image can use on a display with this white and
        // peak, in the units it is rendered in (1.0 = 100 nits).
        float contentPeakNits(float displayWhite, float displayPeak) const;
        // True when the present path requires float transfer (p3extended).
        static bool presentModeNeedsFloatTransfer();

        // GPU interop (no readback): prepare shared image, blit from GL FBO, present.
        // srcFbo is a GL framebuffer name (unsigned = GLuint; avoid OpenGL headers here).
        bool usingGpuInterop() const;
        bool ensureGpuInterop(QOpenGLContext* glctx, const QSize& pixelSize, bool float16);
        bool blitFromGlFramebuffer(unsigned int srcFbo, int width, int height);
        void presentGpuInteropFrame();

    Q_SIGNALS:
        // Emitted once per failure episode (and once on recovery) so the
        // QWidget wrapper can show a message that does not depend on the
        // (possibly broken) Vulkan window.
        void presentFailureChanged(bool active, const QString& message);
        // Emitted when an active failure episode clears, so callers can
        // re-present the current image (pending CPU frames are consumed once).
        void presentRecovered();
        // Emitted on retry ticks while a texture/pipeline failure is active:
        // the caller should re-render so a fresh pending frame is supplied.
        void presentNeedsRefresh();

    protected:
        void exposeEvent(QExposeEvent*) override;
        void resizeEvent(QResizeEvent*) override;
        bool event(QEvent* e) override;

    private:
        void initRhi();
        void releaseRhi(bool preserveFailure = false);
        void ensureTexture(const QSize& pixelSize, bool asFloat);
        bool ensurePipeline();
        void renderFrame();
        // Throttled public entry: only attempts when forced (initial expose /
        // real resize of a valid chain) or the retry interval has elapsed.
        bool ensureSwapChain(bool force = false);
        bool ensureSwapChainNow();
        void reportPresentFailure(bool likelyOom, const char* what);
        void clearPresentFailure();
        void startRetryTimer();
        void onRetryTick();
        void selectSwapChainFormat();
        static PresentMode requestedPresentMode();
        // Compositor SDR white in nits (swapchain / env / 203).
        float resolveSdrWhiteNits() const;
        // Fragment mode: 0 pass, 1 PQ×scale, 2 PQ→linear, 3 sRGB-TF→linear P3
        int presentShaderMode() const;
        float pqSdrWhiteScale() const;
        // After linearization, boost so content 1.0 matches compositor SDR white.
        float linearSdrWhiteMatchScale() const;

        QImage m_pending;
        bool m_hasPending = false;
        std::vector<uint16_t> m_pendingHalf;
        int m_pendingHalfW = 0;
        int m_pendingHalfH = 0;
        bool m_hasPendingHalf = false;
        bool m_texIsFloat = false; // true = RGBA16F sample texture
        bool m_hdr = false;
        bool m_running = false;
        int m_swapchainFormat = 0; // QRhiSwapChain::Format as int
        PresentMode m_presentMode = PresentMode::Pq;
        // From QRhiSwapChainHdrInfo when available; else env / 203 default.
        float m_sdrWhiteLevelNits = 0.f;

        QRhi* m_rhi = nullptr;
        std::unique_ptr<QRhiSwapChain> m_sc;
        std::unique_ptr<QRhiRenderPassDescriptor> m_rp;
        std::unique_ptr<QRhiTexture> m_tex;
        std::unique_ptr<QRhiSampler> m_sampler;
        std::unique_ptr<QRhiBuffer> m_vbuf;
        std::unique_ptr<QRhiBuffer> m_ubuf;
        std::unique_ptr<QRhiShaderResourceBindings> m_srb;
        std::unique_ptr<QRhiGraphicsPipeline> m_pipeline;
        QSize m_texSize;
        bool m_pipelineBuilt = false;
        bool m_vbufUploaded = false;
        // True only after a successful createOrResize(); renderFrame must
        // never call beginFrame() otherwise (currentPixelSize() can look
        // valid after a failed createOrResize()).
        bool m_swapchainValid = false;
        std::chrono::steady_clock::time_point m_lastSwapchainAttempt{};
        // Set when interop creation/blit fails; cleared by the retry timer so
        // interop is retried at most once per retry interval, not per frame.
        bool m_interopFailed = false;
        bool m_deviceLost = false; // set in-frame; RHI rebuild happens in retry tick
        bool m_failureActive = false;
        std::chrono::steady_clock::time_point m_lastTextureAttempt{};
        std::chrono::steady_clock::time_point m_lastPipelineAttempt{};
        QTimer* m_retryTimer = nullptr;
        bool m_gpuInterop = false;
        bool m_sharedDirty = false; // GL wrote shared image this frame
        std::unique_ptr<class GlVkSharedImage> m_shared;
    };

    // QWidget wrapper: embeds VulkanPresentWindow via createWindowContainer.
    //
    // The PresentSurface virtuals below match the signatures this class already
    // declared, so VulkanPresentWidget.cpp needs no changes to satisfy them.
    class VulkanPresentWidget
        : public QWidget
        , public PresentSurface
    {
        Q_OBJECT
    public:
        explicit VulkanPresentWidget(QWidget* parent = nullptr);
        ~VulkanPresentWidget() override;

    private slots:
        void onPresentFailureChanged(bool active, const QString& message);

    public:
        void setFrame(QImage img) override;
        void setFrameHalf(int width, int height, std::vector<uint16_t> rgba16) override;
        void setHdrPresent(bool enabled) override;
        bool hdrPresent() const override;
        VulkanPresentWindow* presentWindow() const { return m_window; }
        static bool presentModeNeedsFloatTransfer()
        {
            return VulkanPresentWindow::presentModeNeedsFloatTransfer();
        }
        // Interface form of the static above; keeps the existing call sites and
        // the .cpp untouched.
        bool needsFloatTransfer() const override { return presentModeNeedsFloatTransfer(); }

        float contentPeakNits(float displayWhite, float displayPeak) const override
        {
            return m_window ? m_window->contentPeakNits(displayWhite, displayPeak) : 0.0f;
        }
        bool usingGpuInterop() const override;
        bool ensureGpuInterop(QOpenGLContext* glctx, const QSize& pixelSize,
                              bool float16) override;
        bool blitFromGlFramebuffer(unsigned int srcFbo, int width, int height) override;
        void presentGpuInteropFrame() override;

    Q_SIGNALS:
        void presentRecovered();
        void presentNeedsRefresh();

    private:
        VulkanPresentWindow* m_window = nullptr;
        QWidget* m_container = nullptr;
        QLabel* m_failureLabel = nullptr;
        bool m_failureShown = false;
    };

} // namespace Rv

#endif

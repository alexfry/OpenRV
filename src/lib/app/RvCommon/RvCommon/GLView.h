//******************************************************************************
// Copyright (c) 2007 Tweak Inc.
// All rights reserved.
//
// SPDX-License-Identifier: Apache-2.0
//
//******************************************************************************
#ifndef __rv_qt__GLView__h__
#define __rv_qt__GLView__h__
#include <TwkGLF/GL.h>
#include <RvCommon/PresentSurface.h>
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>
#include <QOffscreenSurface>
#include <QtCore/QEvent>
#include <QtCore/QTimer>
#include <QImage>
#include <QOpenGLFramebufferObject>
#include <TwkUtil/Timer.h>
#include <boost/thread/thread.hpp>
#include <memory>
#include <vector>

class QWidget;

namespace Rv
{
    class RvDocument;
    class QTGLVideoDevice;
    class DisplayLuminance;

    class GLView
        : public QOpenGLWidget
        , protected QOpenGLFunctions
    {
        Q_OBJECT

    public:
        typedef TwkUtil::Timer Timer;

        GLView(QWidget* parent, QOpenGLContext* sharedContext, RvDocument* doc, bool stereo = false, bool vsync = true,
               bool doubleBuffer = true, int red = 0, int green = 0, int blue = 0, int alpha = 0, bool noResize = true);
        ~GLView();

        static QSurfaceFormat rvGLFormat(bool stereo = false, bool vsync = true, bool doubleBuffer = true, int red = 8, int green = 8,
                                         int blue = 8, int alpha = 8);

        void absolutePosition(int& x, int& y) const;

        QTGLVideoDevice* videoDevice() const { return m_videoDevice; }

        void stopProcessingEvents();

        virtual bool event(QEvent*);
        virtual bool eventFilter(QObject* object, QEvent* event);

        bool firstPaintCompleted() const { return m_firstPaintCompleted; };

        void setContentSize(int w, int h) { m_csize = QSize(w, h); }

        void setMinimumContentSize(int w, int h) { m_msize = QSize(w, h); }

        virtual QSize sizeHint() const;
        virtual QSize minimumSizeHint() const;

        void* syncClosure() const { return m_syncThreadData; }

        QImage readPixels(int x, int y, int w, int h);

        // Device pixel ratio for high DPI displays
        // For reference: https://doc.qt.io/qt-6/highdpi.html
        float devicePixelRatio() const;

        // True when blitting the GL FBO to an alternate present widget (Vulkan
        // QRhi or CPU QWidget) because Qt QOpenGLWidget composite is broken.
        bool usingExternalPresent() const { return m_presentOverlay != nullptr; }

        // White and peak of the display the view is on, and the brightest
        // value the image can use there (see VulkanPresentWindow). In nits,
        // all 0 when unknown.
        struct Luminance
        {
            float contentPeak{0.0f};
            float white{0.0f};
            float peak{0.0f};
        };

        Luminance displayLuminance() const;

        // Attach a present surface created before this GLView (Vulkan seed).
        // Does not take ownership if parented elsewhere.
        void setExternalPresentWidget(QWidget* present);
        // Detach before destroying the overlay: paintGL() casts it every frame.
        void clearExternalPresentWidget();

        // FBO the video device should render into (float present FBO or widget).
        GLuint presentFramebufferObject() const;
        // p3extended (and similar) need float render + transfer for EDR >1.
        bool needsFloatPresentTransfer() const;
        // The present overlay as a backend-neutral surface, or null.
        PresentSurface* presentSurface() const;

    public slots:
        void eventProcessingTimeout();

    protected:
        void initializeGL();
        void resizeGL(int w, int h);
        void paintGL();
        void resizeEvent(QResizeEvent* event) override;
        void moveEvent(QMoveEvent* event) override;
        bool validateReadPixels(int x, int y, int w, int h);
        void debugSaveFramebuffer();
        void updateCpuPresentFallback();
        void syncPresentOverlayGeometry();
        void ensureFloatPresentFbo(const QSize& pixelSize);
        void presentExternalFrame();

    private:
        RvDocument* m_doc;
        boost::thread m_swapThread;
        QTGLVideoDevice* m_videoDevice;
        unsigned int m_lastKey;
        QEvent::Type m_lastKeyType;
        Timer m_activityTimer;
        Timer m_renderTimer;
        QTimer m_eventProcessingTimer;
        bool m_userActive;
        size_t m_renderCount;
        Timer m_activationTimer;
        bool m_firstPaintCompleted;
        QSize m_csize;
        QSize m_msize;
        int m_red;
        int m_green;
        int m_blue;
        int m_alpha;
        bool m_postFirstNonEmptyRender;
        bool m_stopProcessingEvents;
        void* m_syncThreadData;
        QOpenGLContext* m_sharedContext;
        // Child QWidget that paints grabFramebuffer() when Qt's Wayland GL
        // composite path leaves the QOpenGLWidget blank (NVIDIA/Hyprland).
        QWidget* m_presentOverlay;
        // RGBA16F (or 32F) FBO for p3extended float transfer; null when unused.
        std::unique_ptr<QOpenGLFramebufferObject> m_floatPresentFbo;
        // White and peak of the display the view is on. HDR present only.
        std::unique_ptr<DisplayLuminance> m_displayLuminance;
    };

} // namespace Rv

#endif // __rv-qt__GLView__h__

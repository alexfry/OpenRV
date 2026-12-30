//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//
// Follows the diffuse white and peak luminance of the display a window is on.
//
// Qt's QRhiSwapChainHdrInfo only returns fixed defaults on Wayland, so ask the
// compositor through wp_color_management_v1. The compositor announces changes,
// for example when the headroom of the display follows its brightness.
//******************************************************************************
#ifndef __rv_qt__DisplayLuminance__h__
#define __rv_qt__DisplayLuminance__h__

#include <QObject>
#include <QTimer>
#include <memory>

class QScreen;

namespace Rv
{

    class DisplayLuminance : public QObject
    {
        Q_OBJECT

    public:
        explicit DisplayLuminance(QObject* parent = nullptr);
        ~DisplayLuminance() override;

        // Cheap when the screen did not change.
        void setScreen(QScreen* screen);

        // Nits. 0 until known, or when the platform can't tell.
        float white() const { return m_white; }

        float peak() const { return m_peak; }

    Q_SIGNALS:
        void changed();

    private:
        struct Wayland;
        friend struct Wayland;

        void update(float white, float peak);

        std::unique_ptr<Wayland> m_wayland;
        QScreen* m_screen{nullptr}; // identity only, never dereferenced
        QTimer m_settle;
        float m_white{0.0f};
        float m_peak{0.0f};
    };

} // namespace Rv

#endif

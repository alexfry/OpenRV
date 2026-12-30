//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//******************************************************************************
#include <RvCommon/DisplayLuminance.h>

#include <QGuiApplication>
#include <QScreen>

#ifdef RV_WAYLAND_COLOR_MANAGEMENT
#include <cstdint>
#include <cstring>
#include <unistd.h>
#include <wayland-client.h>
#include "color-management-v1-client-protocol.h"
#elif defined(PLATFORM_DARWIN)
#include "DisplayLuminanceMac.h"
#endif

namespace Rv
{

#ifdef RV_WAYLAND_COLOR_MANAGEMENT

    //
    //  Everything runs on Qt's own connection and default event queue, so the
    //  callbacks arrive on the GUI thread.
    //
    struct DisplayLuminance::Source
    {
        explicit Source(DisplayLuminance* owner)
            : owner(owner)
        {
            auto* app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
            wl_display* display = app ? app->display() : nullptr;
            if (!display)
                return;

            static const wl_registry_listener listener = {
                [](void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
                {
                    auto* self = static_cast<Source*>(data);
                    if (!self->manager && !strcmp(interface, wp_color_manager_v1_interface.name))
                    {
                        self->manager =
                            static_cast<wp_color_manager_v1*>(wl_registry_bind(registry, name, &wp_color_manager_v1_interface, 1));
                        wp_color_manager_v1_add_listener(self->manager, &managerListener, self);
                        self->bindOutput();
                    }
                },
                [](void*, wl_registry*, uint32_t) {},
            };
            registry = wl_display_get_registry(display);
            wl_registry_add_listener(registry, &listener, this);
            wl_display_flush(display);
        }

        ~Source()
        {
            // The connection may already be gone when Qt is shutting down.
            if (!qGuiApp)
                return;
            releaseOutput();
            if (manager)
                wp_color_manager_v1_destroy(manager);
            if (registry)
                wl_registry_destroy(registry);
        }

        void setScreen(QScreen* screen)
        {
            releaseOutput();
            auto* native = screen ? screen->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
            output = native ? native->output() : nullptr;
            bindOutput();
        }

        void bindOutput()
        {
            if (!manager || !output || cmOutput)
                return;

            static const wp_color_management_output_v1_listener listener = {
                [](void* data, wp_color_management_output_v1*) { static_cast<Source*>(data)->query(); },
            };
            cmOutput = wp_color_manager_v1_get_output(manager, output);
            wp_color_management_output_v1_add_listener(cmOutput, &listener, this);
            query();
        }

        void query()
        {
            static const wp_image_description_v1_listener listener = {
                [](void*, wp_image_description_v1*, uint32_t, const char*) {},
                [](void* data, wp_image_description_v1* description, uint32_t)
                {
                    auto* self = static_cast<Source*>(data);
                    self->white = self->peak = self->targetPeak = 0;
                    self->info = wp_image_description_v1_get_information(description);
                    wp_image_description_info_v1_add_listener(self->info, &infoListener, self);
                },
            };
            releaseDescription();
            description = wp_color_management_output_v1_get_image_description(cmOutput);
            wp_image_description_v1_add_listener(description, &listener, this);
        }

        void releaseDescription()
        {
            // The compositor destroys the info object after "done"; until then
            // it has to be kept, so only stop listening to it.
            if (info)
                wl_proxy_set_user_data(reinterpret_cast<wl_proxy*>(info), nullptr);
            info = nullptr;
            if (description)
                wp_image_description_v1_destroy(description);
            description = nullptr;
        }

        void releaseOutput()
        {
            releaseDescription();
            if (cmOutput)
                wp_color_management_output_v1_destroy(cmOutput);
            cmOutput = nullptr;
            output = nullptr;
        }

        static const wp_color_manager_v1_listener managerListener;
        static const wp_image_description_info_v1_listener infoListener;

        DisplayLuminance* owner;
        wl_registry* registry{nullptr};
        wp_color_manager_v1* manager{nullptr};
        wl_output* output{nullptr};
        wp_color_management_output_v1* cmOutput{nullptr};
        wp_image_description_v1* description{nullptr};
        wp_image_description_info_v1* info{nullptr};
        uint32_t white{0};
        uint32_t peak{0};
        uint32_t targetPeak{0};
    };

    const wp_color_manager_v1_listener DisplayLuminance::Source::managerListener = {
        [](void*, wp_color_manager_v1*, uint32_t) {}, // supported_intent
        [](void*, wp_color_manager_v1*, uint32_t) {}, // supported_feature
        [](void*, wp_color_manager_v1*, uint32_t) {}, // supported_tf_named
        [](void*, wp_color_manager_v1*, uint32_t) {}, // supported_primaries_named
        [](void*, wp_color_manager_v1*) {},           // done
    };

    const wp_image_description_info_v1_listener DisplayLuminance::Source::infoListener = {
        // done
        [](void* data, wp_image_description_info_v1* info)
        {
            wp_image_description_info_v1_destroy(info);
            if (auto* self = static_cast<Source*>(data))
            {
                self->info = nullptr;
                // The target volume is what the display can show. The primary
                // volume is what the encoding can hold (10000 nits for PQ).
                self->owner->update(float(self->white), float(self->targetPeak ? self->targetPeak : self->peak));
            }
        },
        [](void*, wp_image_description_info_v1*, int32_t fd, uint32_t) { close(fd); },                                       // icc_file
        [](void*, wp_image_description_info_v1*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}, // primaries
        [](void*, wp_image_description_info_v1*, uint32_t) {}, // primaries_named
        [](void*, wp_image_description_info_v1*, uint32_t) {}, // tf_power
        [](void*, wp_image_description_info_v1*, uint32_t) {}, // tf_named
        // luminances
        [](void* data, wp_image_description_info_v1*, uint32_t, uint32_t maxLum, uint32_t referenceLum)
        {
            if (auto* self = static_cast<Source*>(data))
            {
                self->peak = maxLum;
                self->white = referenceLum;
            }
        },
        [](void*, wp_image_description_info_v1*, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t,
           int32_t) {}, // target_primaries
        // target_luminance
        [](void* data, wp_image_description_info_v1*, uint32_t, uint32_t maxLum)
        {
            if (auto* self = static_cast<Source*>(data))
                self->targetPeak = maxLum;
        },
        [](void*, wp_image_description_info_v1*, uint32_t) {}, // target_max_cll
        [](void*, wp_image_description_info_v1*, uint32_t) {}, // target_max_fall
    };

#elif defined(PLATFORM_DARWIN)

    //
    //  macOS only tells the headroom above SDR white, which follows the
    //  brightness setting and starts low until HDR content is on screen. SDR
    //  white is called 100 nits, as everywhere else in RV.
    //
    struct DisplayLuminance::Source
    {
        explicit Source(DisplayLuminance* owner)
            : owner(owner)
        {
            // Queued, so that Qt has updated its screens by the time we ask.
            observer = observeScreenParameters([owner]() { QTimer::singleShot(0, owner, [owner]() { owner->m_source->query(); }); });
        }

        ~Source() { stopObservingScreenParameters(observer); }

        void setScreen(QScreen* newScreen)
        {
            screen = newScreen;
            query();
        }

        void query()
        {
            const float headroom = currentEdrHeadroom(screen);
            owner->update(headroom > 0.f ? 100.f : 0.f, 100.f * headroom);
        }

        DisplayLuminance* owner;
        QScreen* screen{nullptr}; // reset by screenRemoved
        void* observer{nullptr};
    };

#else

    struct DisplayLuminance::Source
    {
        explicit Source(DisplayLuminance*) {}

        void setScreen(QScreen*) {}
    };

#endif

    DisplayLuminance::DisplayLuminance(QObject* parent)
        : QObject(parent)
    {
        // A new peak means a new display shader, so take the last value of a
        // burst (a brightness slider being dragged) rather than all of them.
        m_settle.setSingleShot(true);
        m_settle.setInterval(100);
        connect(&m_settle, &QTimer::timeout, this, &DisplayLuminance::changed);

        // Forget a removed screen: a later one can reuse its address.
        connect(qGuiApp, &QGuiApplication::screenRemoved, this,
                [this](QScreen* screen)
                {
                    if (screen == m_screen)
                        setScreen(nullptr);
                });

        m_source = std::make_unique<Source>(this);
    }

    DisplayLuminance::~DisplayLuminance() = default;

    void DisplayLuminance::setScreen(QScreen* screen)
    {
        if (screen == m_screen)
            return;
        m_screen = screen;
        m_source->setScreen(screen);
    }

    void DisplayLuminance::update(float white, float peak)
    {
        if (white == m_white && peak == m_peak)
            return;
        m_white = white;
        m_peak = peak;
        m_settle.start();
    }

} // namespace Rv

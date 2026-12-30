//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//******************************************************************************
#include "DisplayLuminanceMac.h"

#include <QRect>
#include <QScreen>

#import <AppKit/AppKit.h>

#include <cmath>
#include <utility>

namespace Rv
{

    float currentEdrHeadroom(const QScreen* screen)
    {
        if (!screen)
            return 0.f;

        @autoreleasepool
        {
            // Qt has no public way to get the NSScreen, so match the frames.
            // AppKit's origin is the bottom left of the first screen, Qt's the
            // top left. Mirrored displays share one NSScreen.
            const QRect geometry = screen->geometry();
            NSArray<NSScreen*>* screens = [NSScreen screens];
            const CGFloat firstHeight = screens.count ? NSMaxY(screens[0].frame) : 0;
            for (NSScreen* candidate in screens)
            {
                const NSRect frame = candidate.frame;
                if (std::lround(frame.origin.x) == geometry.x() && std::lround(firstHeight - NSMaxY(frame)) == geometry.y()
                    && std::lround(frame.size.width) == geometry.width() && std::lround(frame.size.height) == geometry.height())
                    return float(candidate.maximumExtendedDynamicRangeColorComponentValue);
            }
        }
        return 0.f;
    }

    void* observeScreenParameters(std::function<void()> callback)
    {
        // AppKit posts this when the headroom changes too, not only when
        // displays come and go.
        id token = [[NSNotificationCenter defaultCenter] addObserverForName:NSApplicationDidChangeScreenParametersNotification
                                                                     object:nil
                                                                      queue:[NSOperationQueue mainQueue]
                                                                 usingBlock:^(NSNotification*) {
                                                                   callback();
                                                                 }];
        return const_cast<void*>(CFBridgingRetain(token));
    }

    void stopObservingScreenParameters(void* token)
    {
        if (!token)
            return;
        id observer = CFBridgingRelease(token);
        [[NSNotificationCenter defaultCenter] removeObserver:observer];
    }

} // namespace Rv

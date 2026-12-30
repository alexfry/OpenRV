//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//
// The AppKit side of DisplayLuminance. Private to RvCommon.
//******************************************************************************
#ifndef __rv_qt__DisplayLuminanceMac__h__
#define __rv_qt__DisplayLuminanceMac__h__

#include <functional>

class QScreen;

namespace Rv
{

    // How far above SDR white the screen can go right now (1 = SDR only). 0 if
    // the screen isn't found.
    float currentEdrHeadroom(const QScreen* screen);

    // Calls back on the main thread when the headroom or the displays change.
    void* observeScreenParameters(std::function<void()> callback);
    void stopObservingScreenParameters(void* token);

} // namespace Rv

#endif

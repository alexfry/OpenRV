//******************************************************************************
// SPDX-License-Identifier: Apache-2.0
//******************************************************************************

#include <IPCore/DisplayHDRMode.h>

#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace IPCore
{
    namespace
    {
        bool envTrue(const char* v)
        {
            return v && *v && strcmp(v, "0") && strcasecmp(v, "false") && strcasecmp(v, "off")
                   && strcasecmp(v, "no");
        }

        DisplayHDRMode modeFromEnv()
        {
            if (!envTrue(getenv("RV_HDR")))
                return DisplayHDRMode::Off;

            return requestedDisplayHDRMode(defaultDisplayHDRMode());
        }

        bool isP3Extended(const char* name)
        {
            for (const char* p3 : {"p3extended", "p3-extended", "p3_extended", "displayp3-extended", "display-p3-extended", "edr-p3",
                                   "edrp3", "p3-srgb", "p3srgb"})
            {
                if (!strcasecmp(name, p3))
                    return true;
            }
            return false;
        }

        // Seeded lazily so the env vars are read once, after main() has set up
        // the environment but before the first graph evaluation.
        DisplayHDRMode& modeRef()
        {
            static DisplayHDRMode mode = modeFromEnv();
            return mode;
        }
    } // namespace

    DisplayHDRMode defaultDisplayHDRMode()
    {
#ifdef PLATFORM_DARWIN
        // Qt's Metal backend exposes no HDR10/PQ swapchain, so PQ on macOS
        // means encoding to something nothing can present.
        return DisplayHDRMode::P3Extended;
#else
        return DisplayHDRMode::PQ;
#endif
    }

    DisplayHDRMode requestedDisplayHDRMode(DisplayHDRMode fallback)
    {
        // RV_HDR_PRESENT picks the surface, and everything but p3extended
        // expects PQ codes in the buffer (p3linear and srgblinear decode them).
        const char* present = getenv("RV_HDR_PRESENT");
        if (present && *present)
            return isP3Extended(present) ? DisplayHDRMode::P3Extended : DisplayHDRMode::PQ;

        const char* encoding = getenv("RV_HDR_ENCODING");
        if (encoding && *encoding)
        {
            if (isP3Extended(encoding) || !strcasecmp(encoding, "p3"))
                return DisplayHDRMode::P3Extended;
            if (!strcasecmp(encoding, "pq") || !strcasecmp(encoding, "st2084"))
                return DisplayHDRMode::PQ;
        }
        return fallback;
    }

    DisplayHDRMode displayHDRMode() { return modeRef(); }

    void setDisplayHDRMode(DisplayHDRMode m) { modeRef() = m; }

    bool displayHDREnabled() { return modeRef() != DisplayHDRMode::Off; }

} // namespace IPCore

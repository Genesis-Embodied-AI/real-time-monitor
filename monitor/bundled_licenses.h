#ifndef RTM_MONITOR_BUNDLED_LICENSES_H
#define RTM_MONITOR_BUNDLED_LICENSES_H

#include <span>

namespace rtm
{
    struct BundledLicense
    {
        char const* name;
        char const* text;
    };

    // The project license comes first. Never empty.
    std::span<BundledLicense const> bundled_licenses();
}

#endif

#ifndef RTM_MONITOR_ENVELOPE_H
#define RTM_MONITOR_ENVELOPE_H

#include <vector>

#include "serie.h"

namespace rtm
{
    // Empty slices have valid == false.
    struct EnvelopeColumn
    {
        bool valid{false};
        Point worst{0, 0};
    };
    std::vector<EnvelopeColumn> max_envelope(Serie const& serie, double x_min, double x_max, std::size_t columns);

    bool time_span(Serie const& serie, double& first, double& last);
}

#endif

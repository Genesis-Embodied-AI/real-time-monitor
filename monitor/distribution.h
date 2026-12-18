#ifndef RTM_MONITOR_DISTRIBUTION_H
#define RTM_MONITOR_DISTRIBUTION_H

#include <vector>

#include "serie.h"

namespace rtm
{
    struct Distribution
    {
        Statistics stats;
        double p50{0};
        double p99{0};
        double p999{0};
        double p9999{0};
        Point worst{0, 0};

        // counts.back() repeats the last bin for PlotStairs.
        std::vector<double> edges;
        std::vector<double> counts;
        std::size_t not_positive{0};  // Excluded from the log bins.
    };

    // Call off the UI thread.
    Distribution analyse(Serie const& serie, double begin, double end, double deadline_factor);
}

#endif

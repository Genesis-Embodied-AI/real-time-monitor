#ifndef RTM_MONITOR_LOG_PAGE_H
#define RTM_MONITOR_LOG_PAGE_H

#include <vector>

#include "log.h"

namespace rtm
{
    class LogPage
    {
    public:
        void draw(Log& log);

    private:
        enum class Filter
        {
            ALL,
            WARNINGS,
            ERRORS,
        };

        bool shown(LogEntry const& entry) const;

        Filter filter_{Filter::ALL};
        uint64_t version_{0};
        bool loaded_{false};
        std::vector<LogEntry> entries_;
        std::vector<std::size_t> visible_;
        bool scroll_to_end_{true};
    };
}

#endif

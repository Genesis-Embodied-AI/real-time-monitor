#ifndef RTM_MONITOR_LOG_H
#define RTM_MONITOR_LOG_H

#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace rtm
{
    enum class LogLevel
    {
        info,
        warning,
        error,
    };

    char const* level_name(LogLevel level);

    struct LogEntry
    {
        LogLevel level{LogLevel::info};
        std::string text;
        std::size_t repeat{1};
        double seconds_since_start{0};
    };

    struct LogMessage
    {
        LogLevel level;
        std::string text;
    };

    // Consecutive identical entries share a repeat count.
    class Log
    {
    public:
        static constexpr std::size_t CAPACITY = 5000;

        void add(LogLevel level, std::string text);
        void info(std::string text) { add(LogLevel::info, std::move(text)); }
        void warning(std::string text) { add(LogLevel::warning, std::move(text)); }
        void error(std::string text) { add(LogLevel::error, std::move(text)); }
        void clear();

        uint64_t version() const;
        std::vector<LogEntry> entries() const;
        bool latest_problem(LogEntry& out) const;

    private:
        mutable std::mutex mutex_;
        std::deque<LogEntry> entries_;
        LogEntry problem_;
        bool has_problem_{false};
        uint64_t version_{0};
        std::chrono::steady_clock::time_point start_{std::chrono::steady_clock::now()};
    };
}

#endif

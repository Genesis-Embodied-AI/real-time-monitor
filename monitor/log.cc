#include "log.h"

namespace rtm
{
    char const* level_name(LogLevel level)
    {
        switch (level)
        {
            case LogLevel::warning: { return "warning"; }
            case LogLevel::error:   { return "error"; }
            case LogLevel::info:    { return "info"; }
        }
        return "info";
    }

    void Log::add(LogLevel level, std::string text)
    {
        std::lock_guard<std::mutex> lock{mutex_};
        double time = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
        if (not entries_.empty() and entries_.back().level == level and entries_.back().text == text)
        {
            entries_.back().repeat += 1;
            entries_.back().seconds_since_start = time;
        }
        else
        {
            if (entries_.size() >= CAPACITY)
            {
                entries_.pop_front();
            }
            entries_.push_back(LogEntry{level, std::move(text), 1, time});
        }

        if (level != LogLevel::info)
        {
            problem_ = entries_.back();
            has_problem_ = true;
        }
        ++version_;
    }

    void Log::clear()
    {
        std::lock_guard<std::mutex> lock{mutex_};
        entries_.clear();
        has_problem_ = false;
        ++version_;
    }

    uint64_t Log::version() const
    {
        std::lock_guard<std::mutex> lock{mutex_};
        return version_;
    }

    std::vector<LogEntry> Log::entries() const
    {
        std::lock_guard<std::mutex> lock{mutex_};
        return std::vector<LogEntry>(entries_.begin(), entries_.end());
    }

    bool Log::latest_problem(LogEntry& out) const
    {
        std::lock_guard<std::mutex> lock{mutex_};
        if (not has_problem_)
        {
            return false;
        }
        out = problem_;
        return true;
    }
}

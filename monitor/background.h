#ifndef RTM_MONITOR_BACKGROUND_H
#define RTM_MONITOR_BACKGROUND_H

#include <chrono>
#include <exception>
#include <future>
#include <string>

#include "log.h"

namespace rtm
{
    // A std::exception from the task is logged and yields false.
    template<typename T>
    bool take_result(std::future<T>& future, T& out, Log& log, char const* task)
    {
        if (not future.valid() or future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        {
            return false;
        }
        try
        {
            out = future.get();
            return true;
        }
        catch (std::exception const& e)
        {
            log.error(std::string{task} + " failed: " + e.what());
        }
        return false;
    }
}

#endif

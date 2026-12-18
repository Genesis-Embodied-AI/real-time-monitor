#ifndef RTM_LIB_PROBE_H
#define RTM_LIB_PROBE_H

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "rtm/io/io.h"
#include "rtm/ring.h"
#include "rtm/os/time.h"

namespace rtm
{
    class Probe;

    class ProbeGuard
    {
    public:
        ProbeGuard(Probe& probe);
        ~ProbeGuard();

        ProbeGuard(ProbeGuard const&) = delete;
        ProbeGuard(ProbeGuard&&) = delete;
        ProbeGuard& operator=(ProbeGuard const&) = delete;
        ProbeGuard& operator=(ProbeGuard&&) = delete;

    private:
        Probe* probe_;
    };

    class Probe
    {
    public:
        // buffered: how long samples may wait for a busy IO, at two samples per period given to init().
        // Past it, samples are dropped in whole start/end pairs: the probe never waits on its IO.
        // A period, priority or threshold update that finds the queue full is dropped too.
        Probe(nanoseconds buffered = 2s);
        ~Probe();

        void init(std::string_view process, std::string_view task_name,
                  nanoseconds process_start_time, nanoseconds task_period, int32_t task_priority,
                  std::unique_ptr<AbstractIO> io);

        void update_priority(int32_t priority);
        void update_period(nanoseconds period);
        void set_threshold(nanoseconds threshold);
        void log(nanoseconds timestamp = since_epoch());
        void flush();

        // Drawn by init(): every file recorded from this probe carries it in its header.
        std::array<uint8_t, 16> const& uuid() const { return uuid_; }

        // Samples dropped because the IO did not take them in time, always in start/end pairs.
        uint64_t dropped_samples() const { return dropped_samples_; }

    private:
        template<typename T>
        void queue_command(uint32_t command, T value);

        nanoseconds period_{};
        int32_t priority_{};

        // Samples logged between two attempts to send the queue.
        static constexpr std::size_t MAX_SAMPLES = 10;
        std::size_t logged_{0};

        // Bytes the IO has not taken yet, sized once by init().
        static constexpr std::size_t REFERENCE_BYTES = sizeof(uint32_t) + sizeof(uint64_t);
        nanoseconds buffered_;
        Ring queue_{};

        bool next_is_end_{false};
        bool dropping_pair_{false};
        uint64_t dropped_samples_{0};

        nanoseconds last_reference_{};
        std::array<uint8_t, 16> uuid_{};

        std::unique_ptr<AbstractIO> io_{};
    };
}

#endif

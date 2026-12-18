#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <random>

#include "commands.h"
#include "parser.h"
#include "probe.h"
#include "serializer.h"

namespace rtm
{
    namespace
    {
        // RFC 9562 version 7: 48-bit big-endian Unix time in milliseconds, then random bits.
        std::array<uint8_t, 16> generate_uuid_v7()
        {
            std::random_device device;
            std::seed_seq seed{device(), device(), device(), device()};
            std::mt19937_64 generator{seed};

            std::array<uint8_t, 16> uuid;
            for (std::size_t i = 0; i < uuid.size(); i += sizeof(uint64_t))
            {
                uint64_t bits = generator();
                std::memcpy(uuid.data() + i, &bits, sizeof(bits));
            }

            uint64_t milliseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(since_epoch()).count());
            for (std::size_t i = 0; i < 6; ++i)
            {
                uuid[i] = static_cast<uint8_t>(milliseconds >> (40 - 8 * i));
            }
            uuid[6] = static_cast<uint8_t>((uuid[6] & 0x0F) | 0x70);
            uuid[8] = static_cast<uint8_t>((uuid[8] & 0x3F) | 0x80);
            return uuid;
        }
    }

    ProbeGuard::ProbeGuard(Probe& probe)
        : probe_(&probe)
    {
        probe_->log();
    }

    ProbeGuard::~ProbeGuard()
    {
        probe_->log();
    }

    Probe::Probe(nanoseconds buffered)
        : buffered_{buffered}
    {
    }

    Probe::~Probe()
    {
        if (io_ != nullptr)
        {
            uint32_t sentinel = ESCAPE | Command::DATA_STREAM_END;
            if (queue_.free() >= sizeof(sentinel))
            {
                queue_.push(&sentinel, sizeof(sentinel));
            }

            // Off the RT path: give a busy reader a bounded chance to take the end of the stream.
            nanoseconds const deadline = since_epoch() + 1s;
            flush();
            while (not queue_.empty() and since_epoch() < deadline)
            {
                sleep(1ms);
                flush();
            }
        }
    }

    template<typename T>
    void Probe::queue_command(uint32_t command, T value)
    {
        uint32_t oob = ESCAPE | command;
        std::size_t needed = sizeof(oob) + sizeof(value);
        // Between a kept start and its end, leave room for the reference the end may need.
        if (next_is_end_ and not dropping_pair_)
        {
            needed += REFERENCE_BYTES;
        }
        if (queue_.free() < needed)
        {
            return;
        }
        queue_.push(&oob, sizeof(oob));
        queue_.push(&value, sizeof(value));
    }

    void Probe::init(std::string_view process, std::string_view task_name,
                         nanoseconds process_start_time, nanoseconds task_period, int32_t task_priority,
                         std::unique_ptr<AbstractIO> io)
    {
        io_ = std::move(io);

        uuid_ = generate_uuid_v7();
        std::vector<uint8_t> header_buffer = build_tick_header(
            uuid_, process_start_time, process, task_name);

        // At least two batches, so that a writable IO always takes a pair.
        std::size_t samples = 2 * MAX_SAMPLES;
        if (task_period > 0ns)
        {
            samples = std::max(samples, static_cast<std::size_t>(2 * (buffered_ / task_period)));
        }
        queue_ = Ring(header_buffer.size() + samples * sizeof(uint32_t) + 2 * REFERENCE_BYTES);
        queue_.push(header_buffer.data(), header_buffer.size());

        // Initial update of period/prio/ref
        update_period(task_period);
        update_priority(task_priority);
    }

    void Probe::update_priority(int32_t priority)
    {
        priority_ = priority;
        queue_command(Command::UPDATE_PRIORITY, priority_);
        flush();
    }

    void Probe::update_period(nanoseconds period)
    {
        period_ = period;
        queue_command(Command::UPDATE_PERIOD, static_cast<uint64_t>(period.count()));
        flush();
    }

    void Probe::set_threshold(nanoseconds threshold)
    {
        queue_command(Command::SET_THRESHOLD, static_cast<uint64_t>(threshold.count()));
        flush();
    }

    void Probe::log(nanoseconds timestamp)
    {
        constexpr nanoseconds MAX_WINDOW = nanoseconds(ESCAPE);

        bool const is_end = next_is_end_;
        next_is_end_ = not is_end;

        // The recorder tells a start from an end by its rank in the stream: drop whole pairs.
        // A kept pair may need a reference for its start and for its end.
        if (not is_end)
        {
            bool const after_drop = dropping_pair_;
            uint32_t const marker = ESCAPE | Command::SAMPLES_DROPPED;
            std::size_t needed = 2 * REFERENCE_BYTES;
            if (after_drop)
            {
                needed += sizeof(marker);
            }
            dropping_pair_ = queue_.free() < needed;

            // So that no interval is read across the dropped samples.
            if (after_drop and not dropping_pair_)
            {
                queue_.push(&marker, sizeof(marker));
            }
        }

        if (dropping_pair_)
        {
            ++dropped_samples_;
        }
        else
        {
            nanoseconds const relative_timestamp = timestamp - last_reference_;
            // A sample word must stay below ESCAPE, and a clock step backward needs a new reference.
            if (relative_timestamp >= MAX_WINDOW or relative_timestamp < 0ns)
            {
                last_reference_ = timestamp;
                queue_command(Command::UPDATE_REFERENCE, static_cast<uint64_t>(last_reference_.count()));
            }
            else
            {
                uint32_t const sample = static_cast<uint32_t>(relative_timestamp.count());
                queue_.push(&sample, sizeof(sample));
            }
        }

        ++logged_;
        if (logged_ >= MAX_SAMPLES)
        {
            flush();
        }
    }

    void Probe::flush()
    {
        logged_ = 0;
        while (not queue_.empty())
        {
            std::size_t const contiguous = queue_.contiguous();
            int64_t const written = io_->write(queue_.front(), static_cast<int64_t>(contiguous));
            if (written < 0)
            {
                // The reader is gone: nothing will take these bytes.
                if (errno != EAGAIN and errno != EINTR)
                {
                    queue_.clear();
                }
                return;
            }

            queue_.pop(static_cast<std::size_t>(written));
            if (static_cast<std::size_t>(written) < contiguous)
            {
                return;
            }
        }
    }
}

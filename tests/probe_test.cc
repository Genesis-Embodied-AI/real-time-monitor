#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <limits>

#include "test_helpers.h"
#include "rtm/io/file.h"
#include "rtm/probe_factory.h"

namespace
{
    // A file sink that can refuse writes (EAGAIN) or take only part of them, like a full socket.
    class ThrottledFile final : public AbstractIO
    {
    public:
        ThrottledFile(std::string const& path)
            : file_(path)
        {
            supported_modes_ = access::Mode::WRITE_ONLY | access::Mode::TRUNCATE;
        }

        int64_t read(void*, int64_t) override { return -1; }

        int64_t write(void const* data, int64_t data_size) override
        {
            if (blocked)
            {
                errno = EAGAIN;
                return -1;
            }
            return file_.write(data, std::min(data_size, max_per_write));
        }

        bool blocked{false};
        int64_t max_per_write{std::numeric_limits<int64_t>::max()};

    protected:
        std::error_code do_open(access::Mode mode) override { return file_.open(mode); }
        std::error_code do_close() override { return file_.close(); }

    private:
        File file_;
    };

    fs::path fresh_dir(char const* name)
    {
        auto dir = fs::temp_directory_path() / name;
        fs::remove_all(dir);
        fs::create_directories(dir);
        return dir;
    }
}

bool test_probe_drops_whole_pairs()
{
    constexpr int PAIRS = 20'000;
    auto dir = fresh_dir("rtm_test_probe_drop");
    auto tick_path = dir / "test.tick";

    uint64_t dropped = 0;
    {
        auto io = std::make_unique<ThrottledFile>(tick_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
        ThrottledFile* sink = io.get();

        Probe probe;
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));

        // 20 s of 1 ms cycles: far more than the queue holds, and several reference updates.
        sink->blocked = true;
        for (int64_t i = 0; i < PAIRS; ++i)
        {
            auto t = START + 20ms + i * 1ms;
            probe.log(t);
            probe.log(t + 100us);
        }
        sink->blocked = false;
        probe.flush();
        dropped = probe.dropped_samples();
    }

    CHECK(dropped > 0, "a blocked sink should make the probe drop samples");
    CHECK(dropped % 2 == 0, "samples must be dropped in start/end pairs");

    auto io = std::make_unique<File>(tick_path.string());
    CHECK(not io->open(access::Mode::READ_ONLY), "cannot open the recording");
    Parser parser(std::move(io));
    parser.load_header();
    CHECK(parser.load_samples(), "failed to load samples");

    auto const& samples = parser.samples();
    CHECK(samples.size() == 2 * PAIRS - dropped, "kept and dropped samples should add up");
    for (std::size_t i = 0; i + 1 < samples.size(); i += 2)
    {
        CHECK(samples[i + 1] - samples[i] == 100us, "every kept sample should still pair a start with its end");
    }
    return true;
}

bool test_probe_partial_writes()
{
    auto dir = fresh_dir("rtm_test_probe_partial");

    {
        auto io = std::make_unique<ThrottledFile>((dir / "test.tick").string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");

        // Odd and smaller than a sample batch: writes split samples and commands.
        io->max_per_write = 37;
        send_probe_data(std::move(io));
    }

    return verify_tick_file(dir);
}

bool test_probe_never_blocks_on_a_stalled_recorder()
{
    auto dir = fresh_dir("rtm_test_probe_stalled");
    std::string sock_path = (dir / "recorder.sock").string();

    // Listens but never reads: the socket fills, as when the recorder waits on the disk.
    LocalListener listener(sock_path);
    CHECK(not listener.listen(1), "local listen() failed");

    Probe probe;
    CHECK(not connect_probe(probe, "test_process", "test_task", START, 1ms, 42, sock_path), "connect_probe() failed");

    auto const begin = since_epoch();
    for (int64_t i = 0; i < 300'000; ++i)
    {
        auto t = START + 20ms + i * 1ms;
        probe.log(t);
        probe.log(t + 100us);
    }
    auto const elapsed = since_epoch() - begin;

    CHECK(elapsed < 2s, "logging should not wait for the recorder");
    CHECK(probe.dropped_samples() > 0, "a full socket should make the probe drop samples");
    return true;
}

bool test_probe_buffers_the_declared_duration()
{
    auto dir = fresh_dir("rtm_test_probe_buffered");
    auto io = std::make_unique<ThrottledFile>((dir / "test.tick").string());
    CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
    ThrottledFile* sink = io.get();

    // 100 ms at 1 ms: room for 100 pairs, the header and commands included.
    Probe probe(100ms);
    probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));
    sink->blocked = true;

    int64_t i = 0;
    for (; i < 80; ++i)
    {
        probe.log(START + 20ms + i * 1ms);
        probe.log(START + 20ms + i * 1ms + 100us);
    }
    CHECK(probe.dropped_samples() == 0, "samples within the buffered duration should wait");

    for (; i < 200; ++i)
    {
        probe.log(START + 20ms + i * 1ms);
        probe.log(START + 20ms + i * 1ms + 100us);
    }
    CHECK(probe.dropped_samples() > 0, "samples past the buffered duration should be dropped");

    sink->blocked = false;
    return true;
}

bool test_probe_recovers_after_a_stall()
{
    constexpr int64_t PAIRS = 5'000;
    auto dir = fresh_dir("rtm_test_probe_recover");
    auto tick_path = dir / "test.tick";

    uint64_t dropped = 0;
    {
        auto io = std::make_unique<ThrottledFile>(tick_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
        ThrottledFile* sink = io.get();

        Probe probe;
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));

        // 5 s stalled then 5 s flowing: drops in the middle, reference updates on both sides.
        for (int64_t i = 0; i < 2 * PAIRS; ++i)
        {
            sink->blocked = (i < PAIRS);
            probe.log(START + 20ms + i * 1ms);
            probe.log(START + 20ms + i * 1ms + 100us);
        }
        dropped = probe.dropped_samples();
    }

    CHECK(dropped > 0, "the stall should drop samples");
    CHECK(dropped % 2 == 0, "samples must be dropped in start/end pairs");

    auto io = std::make_unique<File>(tick_path.string());
    CHECK(not io->open(access::Mode::READ_ONLY), "cannot open the recording");
    Parser parser(std::move(io));
    parser.load_header();
    CHECK(parser.load_samples(), "failed to load samples");

    auto const& samples = parser.samples();
    CHECK(samples.size() == 4 * PAIRS - dropped, "kept and dropped samples should add up");
    for (std::size_t i = 0; i + 1 < samples.size(); i += 2)
    {
        CHECK(samples[i + 1] - samples[i] == 100us, "every kept sample should still pair a start with its end");
    }
    CHECK(samples.back() == 20ms + (2 * PAIRS - 1) * 1ms + 100us, "logging should resume after the stall");

    auto const diff = parser.generate_times_diff();
    CHECK(diff.size() == samples.size() / 2 - 2, "only the interval across the one stall should be left out");
    for (auto const& point : diff)
    {
        CHECK(point.y < 1.5, "no interval should be read across the dropped samples");
    }
    return true;
}

bool test_probe_reference_bounds()
{
    auto dir = fresh_dir("rtm_test_probe_bounds");
    auto tick_path = dir / "test.tick";
    nanoseconds const escape{ESCAPE};

    {
        auto io = std::make_unique<File>(tick_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");

        Probe probe;
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));

        // A delta of exactly ESCAPE, then a clock step backward.
        probe.log(START + 20ms);
        probe.log(START + 20ms + escape);
        probe.log(START + 20ms + escape - 1ms);
        probe.log(START + 20ms + escape - 1ms + 100us);
    }

    auto io = std::make_unique<File>(tick_path.string());
    CHECK(not io->open(access::Mode::READ_ONLY), "cannot open the recording");
    Parser parser(std::move(io));
    parser.load_header();
    CHECK(parser.load_samples(), "failed to load samples");

    auto const& samples = parser.samples();
    CHECK(samples.size() == 4, "every sample should be read back");
    CHECK(samples[1] == 20ms + escape, "a delta of exactly ESCAPE needs a new reference");
    CHECK(samples[2] == 20ms + escape - 1ms, "a sample before the reference needs a new one");
    CHECK(samples[3] == 20ms + escape - 1ms + 100us, "samples after a backward step stay right");
    return true;
}

bool test_probe_ring_wraps()
{
    constexpr int64_t PAIRS = 20'000;
    auto dir = fresh_dir("rtm_test_probe_wrap");
    auto tick_path = dir / "test.tick";

    uint64_t dropped = 0;
    {
        auto io = std::make_unique<ThrottledFile>(tick_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
        ThrottledFile* sink = io.get();

        // A small ring, short writes and stalls every few hundred pairs: the ring wraps many times.
        Probe probe(30ms);
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));
        sink->max_per_write = 37;
        for (int64_t i = 0; i < PAIRS; ++i)
        {
            sink->blocked = (i % 500) < 100;
            probe.log(START + 20ms + i * 1ms);
            probe.log(START + 20ms + i * 1ms + 100us);
        }
        sink->blocked = false;
        dropped = probe.dropped_samples();
    }

    CHECK(dropped % 2 == 0, "samples must be dropped in start/end pairs");

    auto io = std::make_unique<File>(tick_path.string());
    CHECK(not io->open(access::Mode::READ_ONLY), "cannot open the recording");
    Parser parser(std::move(io));
    parser.load_header();
    CHECK(parser.load_samples(), "failed to load samples");

    auto const& samples = parser.samples();
    CHECK(samples.size() == 2 * PAIRS - dropped, "kept and dropped samples should add up");
    for (std::size_t i = 0; i + 1 < samples.size(); i += 2)
    {
        CHECK(samples[i + 1] - samples[i] == 100us, "every kept sample should still pair a start with its end");
    }
    return true;
}

bool test_probe_survives_a_full_queue()
{
    auto dir = fresh_dir("rtm_test_probe_commands");
    auto tick_path = dir / "test.tick";

    {
        auto io = std::make_unique<ThrottledFile>(tick_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
        ThrottledFile* sink = io.get();

        Probe probe;
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));
        sink->blocked = true;

        // More threshold updates than the whole queue holds while the IO is stalled.
        for (int i = 0; i < 5'000; ++i)
        {
            probe.set_threshold(10ms);
        }

        sink->blocked = false;
        probe.flush();
        log_probe_samples(probe);
    }

    // The commands that fit and every sample still decode.
    auto io = std::make_unique<File>(tick_path.string());
    CHECK(not io->open(access::Mode::READ_ONLY), "cannot open the recording");
    Parser parser(std::move(io));
    parser.load_header();
    CHECK(parser.load_samples(), "failed to load samples");
    CHECK(parser.samples().size() == 2 * NUM_SAMPLES, "every sample should be read back");
    return true;
}

bool test_recorder_ignores_dropped_samples()
{
    auto dir = fresh_dir("rtm_test_probe_gap_recorder");
    auto stream_path = dir / "stream.bin";
    auto out_dir = dir / "out";
    fs::create_directories(out_dir);

    uint64_t dropped = 0;
    {
        auto io = std::make_unique<ThrottledFile>(stream_path.string());
        CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open the sink");
        ThrottledFile* sink = io.get();

        // A steady 1 ms loop that never misses its period, behind an IO that stalls for 5 s.
        Probe probe;
        probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));
        probe.set_threshold(5ms);
        for (int64_t i = 0; i < 10'000; ++i)
        {
            sink->blocked = (i >= 2'000) and (i < 7'000);
            probe.log(START + 20ms + i * 1ms);
            probe.log(START + 20ms + i * 1ms + 100us);
        }
        dropped = probe.dropped_samples();
    }
    CHECK(dropped > 0, "the stall should drop samples");

    // The recorder reads the stream as a client: dropped samples are no reason for a dump.
    Recorder recorder(out_dir.string(), 1s, 1s);
    auto client = std::make_unique<File>(stream_path.string());
    CHECK(not client->open(access::Mode::READ_ONLY), "cannot open the stream");
    recorder.add_client(std::move(client));
    for (uintmax_t read = 0; read < fs::file_size(stream_path) + 4096; read += 2048)
    {
        recorder.process();
    }

    CHECK(find_tick_file(out_dir).empty(), "a steady loop should not trigger a blackbox dump");
    return true;
}

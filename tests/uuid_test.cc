#include <algorithm>
#include <array>
#include <thread>
#include <vector>

#include "test_helpers.h"
#include "rtm/io/file.h"

namespace
{
    using Uuid = std::array<uint8_t, 16>;

    bool read_uuid(fs::path const& path, Uuid& uuid)
    {
        auto io = std::make_unique<File>(path.string());
        if (io->open(access::Mode::READ_ONLY))
        {
            return false;
        }
        Parser parser(std::move(io));
        parser.load_header();
        uuid = parser.header().uuid;
        return true;
    }

    std::vector<fs::path> tick_files(fs::path const& dir)
    {
        std::vector<fs::path> files;
        for (auto const& entry : fs::directory_iterator(dir))
        {
            if (entry.path().extension() == ".tick")
            {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    bool is_uuid_v7(Uuid const& uuid)
    {
        return (uuid[6] & 0xF0) == 0x70 and (uuid[8] & 0xC0) == 0x80;
    }

    uint64_t uuid_milliseconds(Uuid const& uuid)
    {
        uint64_t milliseconds = 0;
        for (std::size_t i = 0; i < 6; ++i)
        {
            milliseconds = (milliseconds << 8) | uuid[i];
        }
        return milliseconds;
    }

    uint64_t now_milliseconds()
    {
        return static_cast<uint64_t>(duration_cast<milliseconds>(since_epoch()).count());
    }

    // Records one probe through a Recorder and returns the probe's UUID.
    Uuid record_probe(fs::path const& dir, std::string const& sock_path,
                      nanoseconds threshold, nanoseconds recording_duration,
                      nanoseconds jump, std::vector<int> const& jumps_at)
    {
        Recorder recorder(dir.string(), 5s, recording_duration);
        LocalListener listener(sock_path);
        Uuid uuid{};
        if (listener.listen(1))
        {
            return uuid;
        }

        std::thread probe_thread([&]()
        {
            sleep(50ms);
            auto io = std::make_unique<LocalSocket>(sock_path);
            if (io->open(access::Mode::READ_WRITE))
            {
                printf("  connect failed\n");
                return;
            }

            Probe probe;
            probe.init("test_process", "test_task", START, 100ms, 42, std::move(io));
            uuid = probe.uuid();
            if (threshold > 0ns)
            {
                probe.set_threshold(threshold);
            }

            nanoseconds offset{0};
            for (int i = 0; i < NUM_SAMPLES; ++i)
            {
                if (std::find(jumps_at.begin(), jumps_at.end(), i) != jumps_at.end())
                {
                    offset += jump;
                }
                auto t = START + 20ms + nanoseconds(static_cast<int64_t>(i) * 100'000'000) + offset;
                probe.log(t);
                probe.log(t + 100us);
            }
            probe.flush();
        });

        recorder_loop(recorder, listener, 3s);
        probe_thread.join();
        return uuid;
    }
}


bool test_probe_uuid()
{
    auto tmp_dir = fs::temp_directory_path() / "rtm_test_uuid";
    fs::remove_all(tmp_dir);
    fs::create_directories(tmp_dir);

    Uuid probe_uuids[2];
    Uuid file_uuids[2];
    for (int i = 0; i < 2; ++i)
    {
        auto path = tmp_dir / ("probe_" + std::to_string(i) + ".tick");
        {
            auto io = std::make_unique<File>(path.string());
            CHECK(not io->open(access::Mode::WRITE_ONLY | access::Mode::TRUNCATE), "cannot open file for writing");
            Probe probe;
            uint64_t before = now_milliseconds();
            probe.init("test_process", "test_task", START, 1ms, 42, std::move(io));
            uint64_t after = now_milliseconds();
            log_probe_samples(probe);
            probe_uuids[i] = probe.uuid();
            uint64_t stamp = uuid_milliseconds(probe_uuids[i]);
            CHECK(stamp >= before and stamp <= after, "the UUID time is not the time of init()");
        }
        CHECK(read_uuid(path, file_uuids[i]), "cannot read the header back");
    }

    for (int i = 0; i < 2; ++i)
    {
        CHECK(file_uuids[i] != Uuid{}, "the probe wrote an all zero UUID");
        CHECK(file_uuids[i] == probe_uuids[i], "the header does not carry the probe UUID");
        CHECK(is_uuid_v7(file_uuids[i]), "not a version 7 UUID");
    }
    CHECK(file_uuids[0] != file_uuids[1], "two probes share a UUID");

    fs::remove_all(tmp_dir);
    return true;
}


bool test_recording_keeps_uuid()
{
    auto tmp_dir = fs::temp_directory_path() / "rtm_test_uuid_continuous";
    fs::remove_all(tmp_dir);
    fs::create_directories(tmp_dir);
    std::string sock_path = (fs::temp_directory_path() / "rtm_uuid_continuous.sock").string();

    Uuid probe_uuid = record_probe(tmp_dir, sock_path, 0ns, 5s, 0ns, {});
    CHECK(probe_uuid != Uuid{}, "the probe did not run");

    auto files = tick_files(tmp_dir);
    CHECK(files.size() == 1, "expected one continuous recording");
    Uuid file_uuid;
    CHECK(read_uuid(files[0], file_uuid), "cannot read the header back");
    CHECK(file_uuid == probe_uuid, "the recording does not carry the probe UUID");

    fs::remove_all(tmp_dir);
    return true;
}


bool test_blackbox_snippets_share_uuid()
{
    auto tmp_dir = fs::temp_directory_path() / "rtm_test_uuid_snippets";
    fs::remove_all(tmp_dir);
    fs::create_directories(tmp_dir);
    std::string sock_path = (fs::temp_directory_path() / "rtm_uuid_snippets.sock").string();

    Uuid probe_uuid = record_probe(tmp_dir, sock_path, 500ms, 2s, 5s, {25, 75});
    CHECK(probe_uuid != Uuid{}, "the probe did not run");

    auto files = tick_files(tmp_dir);
    CHECK(files.size() == 2, "expected two snippets for two triggers");
    for (auto const& file : files)
    {
        Uuid file_uuid;
        CHECK(read_uuid(file, file_uuid), "cannot read the header back");
        CHECK(file_uuid == probe_uuid, "a snippet does not carry the probe UUID");
    }

    fs::remove_all(tmp_dir);
    return true;
}

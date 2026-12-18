#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#include "rtm/parser.h"
#include "rtm/metadata.h"
#include "rtm/io/file.h"

#include "main_window.h"
#include "editor.h"

namespace rtm
{
    namespace
    {
        // Blackbox snippets are named "<task>@<offset>s", and their original name "<process>.<task>@<offset>s (<date>)":
        // only that suffix is the snippet offset, an '@' elsewhere in a task name is kept.
        std::string strip_snippet_offset(std::string const& name)
        {
            std::size_t at = name.rfind('@');
            while (at != std::string::npos)
            {
                std::size_t i = at + 1;
                while (i < name.size() and std::isdigit(static_cast<unsigned char>(name[i])))
                {
                    ++i;
                }
                bool is_offset = i > at + 1 and i < name.size() and name[i] == 's';
                bool at_end = i + 1 == name.size() or name.compare(i + 1, 2, " (") == 0;
                if (is_offset and at_end)
                {
                    return name.substr(0, at) + name.substr(i + 1);
                }
                if (at == 0)
                {
                    break;
                }
                at = name.rfind('@', at - 1);
            }
            return name;
        }

        // Without a UUID (all zero, older recordings) a source is its process instance and its task name.
        std::pair<std::array<uint8_t, 16>, std::string> source_key(TickHeader const& header)
        {
            constexpr std::array<uint8_t, 16> NO_UUID{};
            if (header.uuid != NO_UUID)
            {
                return {header.uuid, std::string{}};
            }

            std::string key = header.process;
            key += '\n';
            key += strip_snippet_offset(header.name);
            key += '\n';
            key += std::to_string(header.start_time.count());
            return {header.uuid, key};
        }

        template<typename Task>
        void run_parallel(std::size_t count, Task const& task)
        {
            constexpr unsigned MAX_LOADERS = 8;
            unsigned loaders = std::max(1u, std::min(MAX_LOADERS, std::thread::hardware_concurrency()));
            loaders = std::min<unsigned>(loaders, static_cast<unsigned>(count));
            if (loaders <= 1)
            {
                for (std::size_t i = 0; i < count; ++i)
                {
                    task(i);
                }
                return;
            }

            std::atomic<std::size_t> next{0};
            std::vector<std::thread> workers;
            for (unsigned w = 0; w < loaders; ++w)
            {
                workers.emplace_back([&]()
                {
                    for (std::size_t i = next++; i < count; i = next++)
                    {
                        task(i);
                    }
                });
            }
            for (auto& worker : workers)
            {
                worker.join();
            }
        }
    }

    struct MainWindow::ParsedFile
    {
        std::string path;
        TickHeader header{};
        bool outdated{false};
        bool loaded{false};
        TickMetadata metadata;
        std::vector<Point> diff;
        std::vector<Point> up;
        std::vector<Point> periods;
        milliseconds_f diff_min{};
        milliseconds_f diff_max{};
        milliseconds_f up_min{};
        milliseconds_f up_max{};
        nanoseconds begin{};
        nanoseconds end{};
    };

    MainWindow::ParsedFile MainWindow::parse_file(std::string const& path)
    {
        static std::mutex print_mutex;

        ParsedFile file;
        file.path = path;
        try
        {
            auto io = std::make_unique<rtm::File>(path.c_str());
            io->open(access::Mode::READ_ONLY);
            Parser p{std::move(io)};
            if (not p.load_header())
            {
                printf("Invalid header, skipping: %s\n", path.c_str());
                return file;
            }
            file.header = p.header();
            if (file.header.major < PROTOCOL_MAJOR)
            {
                file.outdated = true;
                return file;
            }

            {
                std::lock_guard<std::mutex> lock{print_mutex};
                p.print_header();
            }

            // Fewer than 3 samples gives an empty diff serie with sentinel bounds.
            if (not p.load_samples() or p.samples().size() < 3)
            {
                printf("Empty file, skipping: %s\n", path.c_str());
                return file;
            }
            p.load_metadata();

            // load_samples() and load_metadata() complete the header (sentinel, data version) that saving needs.
            file.header   = p.header();
            file.metadata = p.metadata();
            file.diff     = p.generate_times_diff();
            file.up       = p.generate_times_up();
            file.periods  = p.generate_periods();
            file.diff_min = p.diff_min();
            file.diff_max = p.diff_max();
            file.up_min   = p.up_min();
            file.up_max   = p.up_max();
            file.begin    = p.begin();
            file.end      = p.end();
            file.loaded   = true;
        }
        catch (std::exception const& e)
        {
            printf("Cannot load %s: %s\n", path.c_str(), e.what());
        }
        return file;
    }

    MainWindow::LoadedCurve MainWindow::build_curve(std::vector<ParsedFile>&& files, ImVec4 color)
    {
        LoadedCurve curve;
        for (auto const& file : files)
        {
            curve.paths.push_back(file.path);
            curve.headers.push_back(file.header);
        }

        std::stable_sort(files.begin(), files.end(),
            [](ParsedFile const& a, ParsedFile const& b) { return a.begin < b.begin; });

        ParsedFile const& first = files.front();
        curve.metadata = first.metadata;
        curve.diff_min = first.diff_min;
        curve.diff_max = first.diff_max;
        curve.up_min   = first.up_min;
        curve.up_max   = first.up_max;
        curve.begin    = first.begin;
        curve.end      = first.end;
        std::string name = strip_snippet_offset(first.header.original_name);

        std::vector<std::vector<Point>> diff;
        std::vector<std::vector<Point>> up;
        std::vector<Point> periods;
        bool has_previous = false;
        nanoseconds previous_begin{};
        nanoseconds previous_end{};
        std::size_t previous_size = 0;
        for (auto& file : files)
        {
            // The same recording loaded twice (e.g. a folder and its backup) would double every sample.
            if (has_previous and file.begin == previous_begin and file.end == previous_end
                and file.diff.size() == previous_size)
            {
                printf("Duplicate recording, its samples are skipped: %s\n", file.path.c_str());
                continue;
            }
            has_previous = true;
            previous_begin = file.begin;
            previous_end = file.end;
            previous_size = file.diff.size();

            curve.diff_min = std::min(curve.diff_min, file.diff_min);
            curve.diff_max = std::max(curve.diff_max, file.diff_max);
            curve.up_min   = std::min(curve.up_min, file.up_min);
            curve.up_max   = std::max(curve.up_max, file.up_max);
            curve.begin    = std::min(curve.begin, file.begin);
            curve.end      = std::max(curve.end, file.end);

            diff.push_back(std::move(file.diff));
            up.push_back(std::move(file.up));
            for (auto const& period : file.periods)
            {
                if (periods.empty() or periods.back().y != period.y)
                {
                    periods.push_back(period);
                }
            }
        }

        curve.diff = std::make_shared<Serie>(name, std::move(diff), color);
        curve.diff->set_display_name(curve.metadata.display_name);
        curve.diff->set_display_weight(curve.metadata.display_weight);
        curve.diff->set_periods(std::vector<Point>{periods});

        curve.up = std::make_shared<Serie>(name, std::move(up), color);
        curve.up->set_display_name(curve.metadata.display_name);
        curve.up->set_display_weight(curve.metadata.display_weight);
        curve.up->set_periods(std::move(periods));
        return curve;
    }

    void MainWindow::add_curve(LoadedCurve&& curve)
    {
        if (curve.diff == nullptr)
        {
            return;
        }

        bool visible = curve.metadata.default_visibility;
        diff_.add_serie(curve.diff, curve.diff_min, curve.diff_max, curve.begin, curve.end, visible);
        up_.add_serie(curve.up, curve.up_min, curve.up_max, curve.begin, curve.end, visible);
        for (std::size_t i = 0; i < curve.paths.size(); ++i)
        {
            editor_.add_curve(curve.paths[i], curve.headers[i], curve.diff, curve.up, visible);
        }
    }

    void MainWindow::load_dataset(std::vector<std::filesystem::path> const& inputs)
    {
        std::vector<std::string> detected_files;
        for (auto const& input : inputs)
        {
            if (std::filesystem::is_directory(input))
            {
                for (auto const& entry : std::filesystem::directory_iterator(input))
                {
                    if (entry.is_regular_file() && entry.path().extension() == ".tick")
                        detected_files.push_back(entry.path().string());
                }
            }
            else if (std::filesystem::is_regular_file(input) && input.extension() == ".tick")
            {
                detected_files.push_back(input.string());
            }
        }
        std::sort(detected_files.begin(), detected_files.end());
        detected_files.erase(std::unique(detected_files.begin(), detected_files.end()), detected_files.end());

        std::vector<ParsedFile> parsed(detected_files.size());
        run_parallel(detected_files.size(), [&](std::size_t i)
        {
            parsed[i] = parse_file(detected_files[i]);
        });

        // Blackbox snippets of one source become one curve.
        std::map<std::pair<std::array<uint8_t, 16>, std::string>, std::vector<ParsedFile>> sources;
        for (auto& file : parsed)
        {
            if (file.outdated)
            {
                pending_migration_.push_back(file.path);
            }
            else if (file.loaded)
            {
                sources[source_key(file.header)].push_back(std::move(file));
            }
        }

        std::vector<std::vector<ParsedFile>> groups;
        std::vector<ImVec4> colors;
        for (auto& source : sources)
        {
            groups.push_back(std::move(source.second));
            colors.push_back(generate_random_color());
        }

        std::vector<LoadedCurve> loaded(groups.size());
        run_parallel(groups.size(), [&](std::size_t i)
        {
            std::string first_path = groups[i].front().path;
            try
            {
                loaded[i] = build_curve(std::move(groups[i]), colors[i]);
            }
            catch (std::exception const& e)
            {
                printf("Cannot load %s: %s\n", first_path.c_str(), e.what());
            }
        });

        for (auto& curve : loaded)
        {
            add_curve(std::move(curve));
        }

        diff_.sort_series();
        up_.sort_series();
    }

    void MainWindow::draw_migration_modal()
    {
        if (not pending_migration_.empty())
        {
            ImGui::OpenPopup("File Migration Required");
        }

        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_Appearing);

        if (ImGui::BeginPopupModal("File Migration Required", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextWrapped(
                "The following files use an older format (v1) and need to be "
                "upgraded to v2.0 to be loaded. This operation modifies the "
                "files in place and is not reversible.");

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            float list_height = std::min(200.0f, static_cast<float>(pending_migration_.size()) * 20.0f);
            ImGui::BeginChild("FileList", ImVec2(0, list_height), true);
            for (auto const& path : pending_migration_)
            {
                ImGui::TextUnformatted(std::filesystem::path(path).filename().c_str());
            }
            ImGui::EndChild();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("Migrate", ImVec2(120, 0)))
            {
                for (auto const& path : pending_migration_)
                {
                    if (migrate_v1_to_v2(path))
                    {
                        std::vector<ParsedFile> files;
                        files.push_back(parse_file(path));
                        if (files.front().loaded)
                        {
                            add_curve(build_curve(std::move(files), generate_random_color()));
                        }
                    }
                }
                pending_migration_.clear();
                diff_.sort_series();
                up_.sort_series();
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Skip", ImVec2(120, 0)))
            {
                pending_migration_.clear();
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void MainWindow::draw()
    {
        draw_migration_modal();

        if (ImGui::BeginMenuBar())
        {
            if (ImGui::BeginMenu("Settings"))
            {
                ImGui::MenuItem("Software anti-aliasing", nullptr,
                    &ImGui::GetStyle().AntiAliasedLines);
                if (ImGui::MenuItem("Envelope display", nullptr, &envelope_))
                {
                    diff_.set_envelope(envelope_);
                    up_.set_envelope(envelope_);
                }
                ImGui::SetItemTooltip("When a pixel holds many samples, draw their min-max band and mean instead of the exact line");
                ImGui::EndMenu();
            }
            ImGui::EndMenuBar();
        }

        if (ImGui::BeginTabBar("GraphsTabBar"))
        {
            diff_.draw();
            up_.draw();
            editor_.draw();
            ImGui::EndTabBar();
        }
    }

}

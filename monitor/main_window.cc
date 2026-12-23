#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#include "rtm/parser.h"
#include "rtm/metadata.h"
#include "rtm/io/file.h"

#include "main_window.h"
#include "editor.h"
#include "theme.h"
#include "widgets.h"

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
        std::vector<LogMessage> messages;
    };

    MainWindow::ParsedFile MainWindow::parse_file(std::string const& path)
    {
        ParsedFile parsed;
        parsed.path = path;
        std::string file = std::filesystem::path(path).filename().string();
        try
        {
            auto io = std::make_unique<rtm::File>(path.c_str());
            std::error_code open_error = io->open(access::Mode::READ_ONLY);
            if (open_error)
            {
                parsed.messages.push_back({LogLevel::error, file + ": cannot be opened: " + open_error.message()});
                return parsed;
            }
            Parser p{std::move(io)};
            std::string header_problem;
            p.set_message_sink([&parsed, &file, &header_problem](std::string const& message)
            {
                header_problem = message;
                parsed.messages.push_back({LogLevel::warning, file + ": " + message});
            });
            if (not p.load_header())
            {
                parsed.messages.clear();
                parsed.messages.push_back({LogLevel::error, file + ": skipped: " + header_problem});
                return parsed;
            }
            parsed.header = p.header();
            if (parsed.header.major < PROTOCOL_MAJOR)
            {
                parsed.outdated = true;
                return parsed;
            }

            // An empty diff series has sentinel bounds: fewer than 3 samples, or only intervals across dropped samples.
            bool loaded = p.load_samples();
            if (loaded)
            {
                parsed.diff = p.generate_times_diff();
            }
            if (parsed.diff.empty())
            {
                parsed.messages.push_back({LogLevel::warning, file + ": skipped, no interval between two iterations."});
                return parsed;
            }
            if (p.header().needs_sentinel_repair())
            {
                parsed.messages.push_back({LogLevel::info,
                    file + ": no end-of-stream marker (the recorder stopped abruptly). Saving metadata repairs it."});
            }
            p.load_metadata();

            // load_samples() and load_metadata() complete the header (sentinel, data version) that saving needs.
            parsed.header   = p.header();
            parsed.metadata = p.metadata();
            parsed.up       = p.generate_times_up();
            parsed.periods  = p.generate_periods();
            parsed.diff_min = p.diff_min();
            parsed.diff_max = p.diff_max();
            parsed.up_min   = p.up_min();
            parsed.up_max   = p.up_max();
            parsed.begin    = p.begin();
            parsed.end      = p.end();

            TickHeader const& header = p.header();
            char summary[512];
            snprintf(summary, sizeof(summary), "%s: %s / %s, format v%u.%u, %zu samples over %.3f s",
                     file.c_str(), header.process.c_str(), header.name.c_str(),
                     static_cast<unsigned>(header.major), static_cast<unsigned>(header.minor),
                     p.samples().size(), std::chrono::duration<double>(p.end() - p.begin()).count());
            parsed.messages.push_back({LogLevel::info, summary});
            parsed.loaded = true;
        }
        catch (std::exception const& e)
        {
            parsed.messages.push_back({LogLevel::error, file + ": cannot be loaded: " + e.what()});
        }
        return parsed;
    }

    MainWindow::LoadedCurve MainWindow::build_curve(std::vector<ParsedFile>&& files, ImVec4 color)
    {
        LoadedCurve curve;
        for (auto& file : files)
        {
            curve.paths.push_back(file.path);
            curve.headers.push_back(file.header);
            for (auto& message : file.messages)
            {
                curve.messages.push_back(std::move(message));
            }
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
            if (has_previous and file.begin == previous_begin and file.end == previous_end
                and file.diff.size() == previous_size)
            {
                curve.messages.push_back({LogLevel::warning,
                    std::filesystem::path(file.path).filename().string()
                    + ": duplicate of another recording of this curve (same start, end and sample count), its samples are skipped."});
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

        auto indexing_start = std::chrono::steady_clock::now();
        std::size_t points = 0;
        for (auto const& segment : diff)
        {
            points += segment.size();
        }
        for (auto const& segment : up)
        {
            points += segment.size();
        }
        curve.diff = std::make_shared<Serie>(name, std::move(diff), color);
        curve.diff->set_display_name(curve.metadata.display_name);
        curve.diff->set_display_weight(curve.metadata.display_weight);
        curve.diff->set_periods(std::vector<Point>{periods});

        curve.up = std::make_shared<Serie>(name, std::move(up), color);
        curve.up->set_display_name(curve.metadata.display_name);
        curve.up->set_display_weight(curve.metadata.display_weight);
        curve.up->set_periods(std::move(periods));

        double indexing_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - indexing_start).count();
        char indexed[256];
        snprintf(indexed, sizeof(indexed), "%s: %zu files, %zu points indexed in %.1f ms",
                 name.c_str(), curve.paths.size(), points, indexing_ms);
        curve.messages.push_back({LogLevel::info, indexed});
        return curve;
    }

    void MainWindow::add_parsed(std::vector<ParsedFile>&& files)
    {
        // Blackbox snippets of one source become one curve.
        std::map<std::pair<std::array<uint8_t, 16>, std::string>, std::vector<ParsedFile>> sources;
        for (auto& file : files)
        {
            if (file.outdated)
            {
                pending_migration_.push_back(file.path);
            }
            else if (file.loaded)
            {
                sources[source_key(file.header)].push_back(std::move(file));
            }
            else
            {
                for (auto& message : file.messages)
                {
                    log_.add(message.level, std::move(message.text));
                }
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
            std::string file = std::filesystem::path(groups[i].front().path).filename().string();
            try
            {
                loaded[i] = build_curve(std::move(groups[i]), colors[i]);
            }
            catch (std::exception const& e)
            {
                loaded[i].messages.push_back({LogLevel::error, file + ": cannot be loaded: " + e.what()});
            }
        });

        for (auto& curve : loaded)
        {
            add_curve(std::move(curve));
        }
    }

    void MainWindow::add_curve(LoadedCurve&& curve)
    {
        for (auto& message : curve.messages)
        {
            log_.add(message.level, std::move(message.text));
        }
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

        std::size_t before = diff_.size();
        add_parsed(std::move(parsed));
        std::size_t curves = diff_.size() - before;
        log_.info("Loaded " + std::to_string(detected_files.size()) + " files as " + std::to_string(curves) + " curves.");
        if (not pending_migration_.empty())
        {
            log_.info(std::to_string(pending_migration_.size()) + " files use format v1 and wait for migration.");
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
        ImGui::SetNextWindowSize(ImVec2(ui::scaled(520.0f), 0.0f), ImGuiCond_Appearing);

        if (ImGui::BeginPopupModal("File Migration Required", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextWrapped(
                "The following files use an older format (v1) and need to be "
                "upgraded to v2.0 to be loaded. This operation modifies the "
                "files in place and is not reversible.");

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            float list_height = std::min(ui::scaled(200.0f), static_cast<float>(pending_migration_.size()) * ImGui::GetTextLineHeightWithSpacing());
            ImGui::BeginChild("FileList", ImVec2(0, list_height), true);
            for (auto const& path : pending_migration_)
            {
                ImGui::TextUnformatted(std::filesystem::path(path).filename().c_str());
            }
            ImGui::EndChild();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("Migrate", ImVec2(ui::scaled(120.0f), 0.0f)))
            {
                for (auto const& path : pending_migration_)
                {
                    std::string file = std::filesystem::path(path).filename().string();
                    if (migrate_v1_to_v2(path))
                    {
                        log_.info(file + ": migrated to format v2.");
                        std::vector<ParsedFile> migrated;
                        migrated.push_back(parse_file(path));
                        add_parsed(std::move(migrated));
                    }
                    else
                    {
                        log_.error(file + ": migration to format v2 failed; the file is unchanged.");
                    }
                }
                pending_migration_.clear();
                diff_.sort_series();
                up_.sort_series();
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Skip", ImVec2(ui::scaled(120.0f), 0.0f)))
            {
                pending_migration_.clear();
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    bool MainWindow::request_quit()
    {
        if (editor_.dirty_count() == 0)
        {
            return true;
        }
        quit_prompt_ = true;
        return false;
    }

    void MainWindow::draw_quit_modal()
    {
        constexpr char const* TITLE = "Unsaved metadata";
        if (quit_after_save_ and not editor_.busy())
        {
            quit_confirmed_ = editor_.dirty_count() == 0;
            quit_after_save_ = false;
        }
        if (quit_prompt_)
        {
            ImGui::OpenPopup(TITLE);
            quit_prompt_ = false;
        }

        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (not ImGui::BeginPopupModal(TITLE, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }

        std::size_t dirty = editor_.dirty_count();
        char text[128];
        char const* plural = "s have";
        if (dirty == 1)
        {
            plural = " has";
        }
        snprintf(text, sizeof(text), "%zu curve%s unsaved metadata changes.", dirty, plural);
        ImGui::TextUnformatted(text);
        ImGui::Spacing();

        if (ui::button("Save and quit", ui::Look::primary, nullptr, "Write the changes into their files, then quit"))
        {
            editor_.save();
            quit_after_save_ = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button("Discard and quit", ui::Look::stop, nullptr, "Quit without writing the changes"))
        {
            quit_confirmed_ = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button("Cancel", ui::Look::plain, nullptr, "Keep the viewer open") or ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void MainWindow::draw()
    {
        draw_migration_modal();
        draw_quit_modal();

        if (ImGui::BeginMenuBar())
        {
            if (ImGui::BeginMenu("Settings"))
            {
                ImGui::MenuItem("Software anti-aliasing", nullptr,
                    &ImGui::GetStyle().AntiAliasedLines);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Help"))
            {
                if (ImGui::MenuItem("Keyboard shortcuts", "?"))
                {
                    shell_.open_shortcuts();
                }
                if (ImGui::MenuItem("About"))
                {
                    shell_.open_about();
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenuBar();
        }

        shell_.draw();
        end_shortcut_frame();
    }

}

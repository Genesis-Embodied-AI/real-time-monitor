#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

#include "rtm/parser.h"
#include "rtm/metadata.h"
#include "rtm/io/file.h"

#include "main_window.h"
#include "editor.h"

namespace rtm
{
    MainWindow::LoadedFile MainWindow::parse_file(std::string const& path, ImVec4 color)
    {
        static std::mutex print_mutex;

        LoadedFile file;
        file.path = path;

        auto io = std::make_unique<rtm::File>(path.c_str());
        io->open(access::Mode::READ_ONLY);
        Parser p{std::move(io)};
        p.load_header();
        file.header = p.header();

        if (p.header().major < PROTOCOL_MAJOR)
        {
            file.missing_major = PROTOCOL_MAJOR - p.header().major;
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
            file.empty = true;
            return file;
        }
        p.load_metadata();
        file.metadata = p.metadata();
        // load_samples() and load_metadata() complete the header (sentinel, data version) that saving needs.
        file.header = p.header();

        file.diff = std::make_shared<Serie>(file.header.original_name, p.generate_times_diff(), color);
        file.diff->set_display_name(file.metadata.display_name);
        file.diff->set_display_weight(file.metadata.display_weight);
        file.diff->set_periods(p.generate_periods());

        file.up = std::make_shared<Serie>(file.header.original_name, p.generate_times_up(), color);
        file.up->set_display_name(file.metadata.display_name);
        file.up->set_display_weight(file.metadata.display_weight);
        file.up->set_periods(p.generate_periods());

        file.diff_min = p.diff_min();
        file.diff_max = p.diff_max();
        file.up_min   = p.up_min();
        file.up_max   = p.up_max();
        file.begin    = p.begin();
        file.end      = p.end();
        return file;
    }

    int MainWindow::add_file(LoadedFile&& file)
    {
        if (file.missing_major > 0)
        {
            return file.missing_major;
        }
        if (file.empty)
        {
            return 0;
        }

        bool visible = file.metadata.default_visibility;
        diff_.add_serie(file.diff, file.diff_min, file.diff_max, file.begin, file.end, visible);
        up_.add_serie(file.up, file.up_min, file.up_max, file.begin, file.end, visible);
        editor_.add_curve(file.path, file.header, std::move(file.diff), std::move(file.up), visible);
        return 0;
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

        std::vector<ImVec4> colors;
        colors.reserve(detected_files.size());
        for (std::size_t i = 0; i < detected_files.size(); ++i)
        {
            colors.push_back(generate_random_color());
        }

        constexpr unsigned MAX_LOADERS = 8;
        unsigned loaders = std::max(1u, std::min(MAX_LOADERS, std::thread::hardware_concurrency()));
        loaders = std::min<unsigned>(loaders, static_cast<unsigned>(detected_files.size()));

        std::vector<LoadedFile> loaded(detected_files.size());
        std::atomic<std::size_t> next_file{0};
        std::vector<std::thread> workers;
        for (unsigned w = 0; w < loaders; ++w)
        {
            workers.emplace_back([&]()
            {
                for (std::size_t i = next_file++; i < detected_files.size(); i = next_file++)
                {
                    try
                    {
                        loaded[i] = parse_file(detected_files[i], colors[i]);
                    }
                    catch (std::exception const& e)
                    {
                        printf("Cannot load %s: %s\n", detected_files[i].c_str(), e.what());
                        loaded[i].path = detected_files[i];
                        loaded[i].empty = true;
                    }
                }
            });
        }
        for (auto& worker : workers)
        {
            worker.join();
        }

        for (auto& file : loaded)
        {
            if (add_file(std::move(file)) > 0)
            {
                pending_migration_.push_back(file.path);
            }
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
                        add_file(parse_file(path, generate_random_color()));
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

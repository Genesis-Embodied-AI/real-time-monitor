#include <algorithm>
#include <cstdio>
#include <string>
#include <implot.h>

#include "bundled_licenses.h"
#include "shell.h"
#include "theme.h"
#include "widgets.h"

namespace rtm
{
    namespace
    {
        float group_spacing()
        {
            return ui::scaled(16.0f);
        }

        constexpr float MIN_SIDE_WIDTH = 160.0f;
        constexpr float MIN_CENTER_WIDTH = 240.0f;
    }

    Shell::Shell(Editor& editor, Plot& diff, Plot& up, Log& log)
        : workspace_{editor, diff, up, log}
        , log_{log}
        , left_width_{ui::scaled(430.0f)}
        , right_width_{ui::scaled(300.0f)}
    {
    }

    void Shell::handle_shortcuts()
    {
        ImGuiIO const& io = ImGui::GetIO();
        if (io.KeyCtrl and ImGui::IsKeyPressed(ImGuiKey_B, false))
        {
            show_left_ = not show_left_;
        }
        bool no_popup = not ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        if (io.KeyCtrl and ImGui::IsKeyPressed(ImGuiKey_S, false) and no_popup and workspace_.editor().dirty_count() > 0)
        {
            workspace_.editor().save();
        }
        if (typed('/'))
        {
            show_left_ = true;
        }

        if (typed('1'))
        {
            workspace_.page = Page::ANALYZE;
            workspace_.view = View::PERIOD;
        }
        if (typed('2'))
        {
            workspace_.page = Page::ANALYZE;
            workspace_.view = View::BUSY;
        }
        if (typed('3'))
        {
            workspace_.page = Page::ANALYZE;
            workspace_.view = View::BOTH;
        }
        if (typed('4'))
        {
            workspace_.page = Page::METADATA;
        }
        if (typed('5'))
        {
            workspace_.page = Page::LOG;
        }
        if (typed('?'))
        {
            show_shortcuts_ = true;
        }
        if (shortcuts_enabled() and ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
        {
            workspace_.go_back();
        }
        if ((typed('u') or typed('U')) and workspace_.plot(Kind::PERIOD).deadline_reason() == nullptr)
        {
            workspace_.relative = not workspace_.relative;
        }
        if (typed('l') or typed('L'))
        {
            workspace_.set_log_y(not workspace_.log_y());
        }
        if (typed('e') or typed('E'))
        {
            bool envelope = not workspace_.plot(Kind::PERIOD).envelope();
            workspace_.plot(Kind::PERIOD).set_envelope(envelope);
            workspace_.plot(Kind::BUSY).set_envelope(envelope);
        }

        bool fit = typed('f') or (shortcuts_enabled() and ImGui::IsKeyPressed(ImGuiKey_Escape, false));
        if (fit)
        {
            workspace_.fit_x();
            workspace_.plot(Kind::PERIOD).fit_y();
            workspace_.plot(Kind::BUSY).fit_y();
        }
    }

    void Shell::draw()
    {
        if (not workspace_.range_ready())
        {
            workspace_.fit_x();
        }

        workspace_.refresh();
        workspace_.editor().draw_modals();
        if (workspace_.relative and workspace_.plot(Kind::PERIOD).deadline_reason() != nullptr)
        {
            workspace_.relative = false;
        }
        workspace_.plot(Kind::PERIOD).set_scale(workspace_.relative, workspace_.log_y_of(Kind::PERIOD));
        workspace_.plot(Kind::BUSY).set_scale(workspace_.relative, workspace_.log_y_of(Kind::BUSY));
        curve_list_.update(workspace_, show_left_);
        if (not workspace_.has_focus() and not curve_list_.ordered().empty())
        {
            workspace_.focus(static_cast<int>(curve_list_.ordered().front()));
        }

        handle_shortcuts();
        draw_top_bar();

        float footer_height = ImGui::GetFrameHeightWithSpacing();
        float body_height = std::max(1.0f, ImGui::GetContentRegionAvail().y - footer_height);
        float total_width = ImGui::GetContentRegionAvail().x;

        float left_part = 0.0f;
        if (show_left_)
        {
            left_part = left_width_ + splitter_thickness();
        }

        if (show_left_)
        {
            ImGui::BeginChild("##left", ImVec2(left_width_, body_height), ImGuiChildFlags_Borders);
            draw_curve_panel();
            ImGui::EndChild();

            ImGui::SameLine(0.0f, 0.0f);
            float max_left = total_width - right_width_ - ui::scaled(MIN_CENTER_WIDTH) - 2.0f * splitter_thickness();
            vertical_splitter("##left_splitter", left_width_, ui::scaled(MIN_SIDE_WIDTH), max_left, body_height, false);
            ImGui::SameLine(0.0f, 0.0f);
        }

        float center_width = std::max(1.0f, total_width - left_part - right_width_ - splitter_thickness());
        ImGui::BeginChild("##center", ImVec2(center_width, body_height), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (workspace_.page == Page::ANALYZE)
        {
            draw_analyze();
        }
        else if (workspace_.page == Page::METADATA)
        {
            metadata_page_.draw(workspace_, curve_list_.ordered());
        }
        else
        {
            log_page_.draw(log_);
        }
        ImGui::EndChild();

        ImGui::SameLine(0.0f, 0.0f);
        float max_right = total_width - left_part - ui::scaled(MIN_CENTER_WIDTH) - splitter_thickness();
        vertical_splitter("##right_splitter", right_width_, ui::scaled(MIN_SIDE_WIDTH), max_right, body_height, true);
        ImGui::SameLine(0.0f, 0.0f);

        ImGui::BeginChild("##inspector", ImVec2(0.0f, body_height), ImGuiChildFlags_Borders);
        inspector_.draw(workspace_);
        ImGui::EndChild();

        draw_footer();
        draw_shortcuts_modal();
        draw_about_modal();
        workspace_.track_history();
    }

    void Shell::draw_top_bar()
    {
        char metadata_label[64];
        std::size_t dirty = workspace_.editor().dirty_count();
        if (dirty > 0)
        {
            snprintf(metadata_label, sizeof(metadata_label), "Metadata (%zu)###metadata_page", dirty);
        }
        else
        {
            snprintf(metadata_label, sizeof(metadata_label), "Metadata###metadata_page");
        }
        ui::Choice<Page> const pages[] = {
            {Page::ANALYZE, "Analyze", "Plots, spikes and statistics"},
            {Page::METADATA, metadata_label, "Display names, weights and default visibility stored in each file (4)"},
            {Page::LOG, "Log", "Loader and save messages (5)"},
        };
        ui::segmented("##page", pages, workspace_.page);

        ImGui::SameLine(0.0f, group_spacing());
        ui::Choice<View> const views[] = {
            {View::PERIOD, "Period", "Times diff: time between two iterations (1)"},
            {View::BUSY, "Busy", "Times up: time spent in the loop body (2)"},
            {View::BOTH, "Both", "Period and Busy stacked on a shared time axis (3)"},
        };
        ui::segmented("##view", views, workspace_.view);

        Plot& diff = workspace_.plot(Kind::PERIOD);
        Plot& up = workspace_.plot(Kind::BUSY);
        float factor_width = ui::scaled(60.0f);

        ImGui::SameLine(0.0f, group_spacing());
        char const* units_reason = diff.deadline_reason();
        ui::Choice<bool> const units[] = {
            {false, "ms", "Samples in milliseconds (U)"},
            {true, "x period", "Samples divided by their declared period, so loops of every rate share one scale (U)", units_reason},
        };
        ui::segmented("##units", units, workspace_.relative);
        ImGui::SameLine();
        bool log_y = workspace_.log_y();
        if (ImGui::Checkbox("Log Y", &log_y))
        {
            workspace_.set_log_y(log_y);
        }
        ImGui::SetItemTooltip("Logarithmic Y axis of the plots shown, each plot keeping its own (L)");
        ImGui::SameLine();
        bool envelope = workspace_.plot(Kind::PERIOD).envelope();
        if (ImGui::Checkbox("Envelope", &envelope))
        {
            workspace_.plot(Kind::PERIOD).set_envelope(envelope);
            workspace_.plot(Kind::BUSY).set_envelope(envelope);
        }
        ImGui::SetItemTooltip("Where a pixel holds many samples, draw their min-max band and mean, with deadline misses marked, instead of the exact line (E)");

        ImGui::SameLine(0.0f, group_spacing());
        ImGui::AlignTextToFramePadding();
        ui::muted("Late >");
        ImGui::SameLine();
        char const* late_reason = diff.deadline_reason();
        float late = diff.deadline_factor();
        ImGui::SetNextItemWidth(factor_width);
        ui::begin_greyed(late_reason);
        if (ImGui::InputFloat("##late_factor", &late, 0.0f, 0.0f, "%.2f"))
        {
            diff.set_deadline_factor(late);
        }
        ui::end_greyed(late_reason);
        if (late_reason == nullptr)
        {
            ImGui::SetItemTooltip("A period above this multiple of the declared task period is late.");
        }
        ImGui::SameLine();
        ui::muted("x period");

        ImGui::SameLine(0.0f, group_spacing());
        ui::muted("Overrun >");
        ImGui::SameLine();
        char const* overrun_reason = up.deadline_reason();
        float overrun = up.deadline_factor();
        ImGui::SetNextItemWidth(factor_width);
        ui::begin_greyed(overrun_reason);
        if (ImGui::InputFloat("##overrun_factor", &overrun, 0.0f, 0.0f, "%.2f"))
        {
            up.set_deadline_factor(overrun);
        }
        ui::end_greyed(overrun_reason);
        if (overrun_reason == nullptr)
        {
            ImGui::SetItemTooltip("A busy time above this multiple of the declared task period is an overrun.");
        }
        ImGui::SameLine();
        ui::muted("x period");

        char const* back_reason = nullptr;
        if (not workspace_.can_go_back())
        {
            back_reason = "No previous view yet. Zoom, pan, switch view or focus a curve first.";
        }
        float back_width = ImGui::CalcTextSize("Back").x + ImGui::CalcTextSize("?").x
                         + ImGui::GetStyle().FramePadding.x * 4.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::SameLine();
        ui::align_right(back_width);
        if (ui::button("Back", ui::Look::ghost, back_reason, "Previous window, view and focus (Backspace)"))
        {
            workspace_.go_back();
        }
        ImGui::SameLine();
        if (ui::button("?", ui::Look::ghost, nullptr, "Keyboard shortcuts (?)"))
        {
            show_shortcuts_ = true;
        }
    }

    void Shell::draw_shortcuts_modal()
    {
        constexpr char const* TITLE = "Keyboard shortcuts";
        if (show_shortcuts_)
        {
            ImGui::OpenPopup(TITLE);
            show_shortcuts_ = false;
        }
        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        bool open = true;
        if (not ImGui::BeginPopupModal(TITLE, &open, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }

        struct Entry
        {
            char const* keys;
            char const* action;
        };
        Entry const entries[] = {
            {"1  2  3", "Period, Busy, Both view"},
            {"4  5", "Metadata page, Log page"},
            {"/", "Filter the curve list"},
            {"Ctrl+B", "Show or hide the curve list"},
            {"S", "Solo the focused curve; again to restore"},
            {"M", "Show or hide the focused curve"},
            {"A  Shift+A  I", "Show, hide, invert the curves matching the filter"},
            {"[  ]", "Focus the previous / next shown curve"},
            {"J  K", "Next / previous spike, zoomed"},
            {"Enter", "Zoom to the selected spike"},
            {"Shift+click", "Pin a sample: the tooltip then shows the time to it, also across the Both view"},
            {"Shift+click empty", "Remove the pin"},
            {"U", "Samples in ms or as a multiple of their period"},
            {"L", "Logarithmic Y axis"},
            {"E", "Envelope (min-max band and mean) or exact line"},
            {"Esc  F", "Fit the shown curves"},
            {"Backspace", "Previous window, view and focus"},
            {"Ctrl+S", "Save metadata changes"},
            {"Alt+Up  Alt+Down", "Same field in the previous / next row (Metadata page)"},
            {"?", "This list"},
        };
        if (ImGui::BeginTable("##shortcuts", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
        {
            for (Entry const& entry : entries)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(entry.keys);
                ImGui::TableNextColumn();
                ui::muted(entry.action);
            }
            ImGui::EndTable();
        }
        ui::note("Mouse: drag to pan, wheel to zoom, right-drag to zoom to a range, double-click to fit, "
                 "click a sample to focus its curve.");
        if (ui::button("Close", ui::Look::plain) or ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void Shell::draw_about_modal()
    {
        constexpr char const* TITLE = "About real-time-monitor";
        if (show_about_)
        {
            ImGui::OpenPopup(TITLE);
            show_about_ = false;
        }
        ImGuiViewport const* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        bool open = true;
        if (not ImGui::BeginPopupModal(TITLE, &open, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }

        ui::muted("Licenses of the viewer and of the third-party code and fonts it contains.");

        float const height = std::min(ui::scaled(420.0f), viewport->WorkSize.y * 0.7f);
        float const text_width = std::min(ui::scaled(700.0f), viewport->WorkSize.x * 0.6f);
        auto const licenses = bundled_licenses();
        if (ImGui::BeginChild("##license_names", ImVec2(ui::scaled(170.0f), height), ImGuiChildFlags_Borders))
        {
            for (std::size_t i = 0; i < licenses.size(); ++i)
            {
                if (ImGui::Selectable(licenses[i].name, i == selected_license_))
                {
                    selected_license_ = i;
                }
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        // One child per license, so each keeps its own scroll position.
        if (ImGui::BeginChild(licenses[selected_license_].name, ImVec2(text_width, height), ImGuiChildFlags_Borders))
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(licenses[selected_license_].text);
            ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();

        if (ui::button("Close", ui::Look::plain) or ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void Shell::draw_curve_panel()
    {
        curve_list_.draw(workspace_);
    }

    void Shell::draw_analyze()
    {
        float const min_spikes_height = ui::scaled(80.0f);
        float const min_plot_height = ui::scaled(150.0f);
        constexpr float OVERVIEW_HEIGHT = 40.0f;

        spikes_.update(workspace_);

        overview_.draw(workspace_, ui::scaled(OVERVIEW_HEIGHT));

        float available = ImGui::GetContentRegionAvail().y;
        float max_spikes = available - min_plot_height - splitter_thickness();
        spikes_height_ = std::clamp(spikes_height_, min_spikes_height, std::max(min_spikes_height, max_spikes));
        draw_plots(available - spikes_height_ - splitter_thickness() - ImGui::GetStyle().ItemSpacing.y);

        horizontal_splitter("##spikes_splitter", spikes_height_, min_spikes_height, max_spikes, true);

        ImGui::BeginChild("##spikes", ImVec2(0.0f, 0.0f));
        spikes_.draw(workspace_);
        ImGui::EndChild();
    }

    void Shell::draw_plots(float height)
    {
        downsampled_ = false;
        height = std::max(1.0f, height);
        if (workspace_.view != View::BOTH)
        {
            draw_plot(workspace_.primary_kind(), height);
            return;
        }

        float half = std::max(1.0f, (height - ImGui::GetStyle().ItemSpacing.y) * 0.5f);
        if (ImPlot::BeginAlignedPlots("##aligned"))
        {
            draw_plot(Kind::PERIOD, half);
            draw_plot(Kind::BUSY, half);
            ImPlot::EndAlignedPlots();
        }
    }

    void Shell::draw_plot(Kind kind, float height)
    {
        Serie const* focused = nullptr;
        if (workspace_.has_focus())
        {
            focused = workspace_.serie(static_cast<std::size_t>(workspace_.focused), kind).get();
        }

        PlotResult result = workspace_.plot(kind).draw(ImVec2(-1.0f, height),
            &workspace_.x_min, &workspace_.x_max, focused, workspace_.pin, [this, kind]() { spikes_.draw_marker(kind, workspace_.plot(kind)); });
        downsampled_ = downsampled_ or result.downsampled;

        if (result.clicked != nullptr)
        {
            int index = workspace_.index_of(result.clicked);
            if (index >= 0)
            {
                workspace_.focus(index);
            }
        }
    }

    void Shell::draw_footer()
    {
        char begin[32];
        char end[32];
        char span[32];
        format_duration(begin, sizeof(begin), seconds_f{workspace_.x_min}, 3);
        format_duration(end, sizeof(end), seconds_f{workspace_.x_max}, 3);
        format_duration(span, sizeof(span), seconds_f{workspace_.x_max - workspace_.x_min}, 3);

        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%zu / %zu curves shown", workspace_.visible_count(), workspace_.rows().size());
        ImGui::SameLine(0.0f, group_spacing());
        ImGui::TextDisabled("Window %s - %s (%s)", begin, end, span);

        ImGui::SameLine(0.0f, group_spacing());
        if (downsampled_)
        {
            ImGui::TextColored(ui::vec(ui::colour::WARN), "Downsampled: min/max per pixel, every peak drawn");
        }
        else
        {
            ImGui::TextColored(ui::vec(ui::colour::OK), "Raw samples");
        }

        draw_status_corner();
    }

    void Shell::draw_status_corner()
    {
        LogEntry problem;
        if (not log_.latest_problem(problem))
        {
            constexpr char const* ALL_GOOD = "No warning";
            ImGui::SameLine();
            ui::align_right(ImGui::CalcTextSize(ALL_GOOD).x + ui::scaled(14.0f));
            ui::dot(ui::Tone::ok);
            ImGui::SameLine();
            ui::muted(ALL_GOOD);
            return;
        }

        constexpr std::size_t MAX_CHARS = 90;
        std::string text = problem.text;
        if (text.size() > MAX_CHARS)
        {
            text = text.substr(0, MAX_CHARS - 3) + "...";
        }
        if (problem.repeat > 1)
        {
            text += " (x" + std::to_string(problem.repeat) + ")";
        }
        text += "###status_corner";

        ui::Tone tone = ui::Tone::warn;
        if (problem.level == LogLevel::error)
        {
            tone = ui::Tone::bad;
        }
        float text_width = ImGui::CalcTextSize(text.c_str(), nullptr, true).x;
        float width = text_width + ImGui::GetStyle().FramePadding.x * 2.0f + ui::scaled(14.0f);
        ImGui::SameLine();
        ui::align_right(width);
        ui::dot(tone);
        ImGui::SameLine(0.0f, ui::scaled(4.0f));
        if (ui::small_button(text.c_str(), ui::Look::ghost, nullptr, "Latest warning or error. Click to open the Log (5)."))
        {
            workspace_.page = Page::LOG;
        }
    }
}

#include <algorithm>
#include <cstdio>
#include <string>

#include "log_page.h"
#include "theme.h"

namespace rtm
{
    namespace
    {
        ui::Tone tone_of(LogLevel level)
        {
            switch (level)
            {
                case LogLevel::warning: { return ui::Tone::warn; }
                case LogLevel::error:   { return ui::Tone::bad; }
                case LogLevel::info:    { return ui::Tone::idle; }
            }
            return ui::Tone::idle;
        }
    }

    bool LogPage::shown(LogEntry const& entry) const
    {
        if (filter_ == Filter::ERRORS)
        {
            return entry.level == LogLevel::error;
        }
        if (filter_ == Filter::WARNINGS)
        {
            return entry.level != LogLevel::info;
        }
        return true;
    }

    void LogPage::draw(Log& log)
    {
        bool refilter = false;
        uint64_t version = log.version();
        if (not loaded_ or version != version_)
        {
            entries_ = log.entries();
            version_ = version;
            loaded_ = true;
            refilter = true;
            scroll_to_end_ = true;
        }

        ui::Choice<Filter> const filters[] = {
            {Filter::ALL, "All", "Every message"},
            {Filter::WARNINGS, "Warnings", "Warnings and errors"},
            {Filter::ERRORS, "Errors", "Errors only"},
        };
        if (ui::segmented("##level", filters, filter_))
        {
            refilter = true;
        }
        if (refilter)
        {
            visible_.clear();
            for (std::size_t i = 0; i < entries_.size(); ++i)
            {
                if (shown(entries_[i]))
                {
                    visible_.push_back(i);
                }
            }
        }

        char const* empty_reason = nullptr;
        if (visible_.empty())
        {
            empty_reason = "No message to copy with this filter.";
        }
        ImGui::SameLine(0.0f, ui::scaled(16.0f));
        if (ui::button("Copy", ui::Look::plain, empty_reason, "Copy the listed messages to the clipboard"))
        {
            std::string text;
            for (std::size_t i : visible_)
            {
                LogEntry const& entry = entries_[i];
                char head[64];
                snprintf(head, sizeof(head), "%10.3f  %-7s  ", entry.seconds_since_start, level_name(entry.level));
                text += head;
                text += entry.text;
                if (entry.repeat > 1)
                {
                    text += "  (x" + std::to_string(entry.repeat) + ")";
                }
                text += '\n';
            }
            ImGui::SetClipboardText(text.c_str());
        }
        ImGui::SameLine();
        char const* clear_reason = nullptr;
        if (entries_.empty())
        {
            clear_reason = "The log is empty.";
        }
        if (ui::button("Clear", ui::Look::ghost, clear_reason, "Forget every message"))
        {
            log.clear();
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        char count[64];
        snprintf(count, sizeof(count), "%zu / %zu lines", visible_.size(), entries_.size());
        ui::muted(count);

        ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
        ImVec2 outer_size(0.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y));
        if (not ImGui::BeginTable("##log", 3, flags, outer_size))
        {
            return;
        }
        ImGui::TableSetupColumn("##time");
        ImGui::TableSetupColumn("##level");
        ImGui::TableSetupColumn("##text", ImGuiTableColumnFlags_WidthStretch);

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible_.size()));
        while (clipper.Step())
        {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                LogEntry const& entry = entries_[visible_[static_cast<std::size_t>(row)]];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                char time[32];
                snprintf(time, sizeof(time), "%.3f s", entry.seconds_since_start);
                ui::muted(time);
                ImGui::TableNextColumn();
                ui::dot(tone_of(entry.level));
                ImGui::SameLine();
                ui::muted(level_name(entry.level));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(entry.text.c_str());
                if (ImGui::CalcTextSize(entry.text.c_str()).x > ImGui::GetColumnWidth())
                {
                    ImGui::SetItemTooltip("%s", entry.text.c_str());
                }
                if (entry.repeat > 1)
                {
                    ImGui::SameLine();
                    char repeat[32];
                    snprintf(repeat, sizeof(repeat), "x%zu", entry.repeat);
                    ui::pill(repeat, ui::Tone::idle);
                }
            }
        }
        if (scroll_to_end_)
        {
            ImGui::SetScrollHereY(1.0f);
            scroll_to_end_ = false;
        }
        ImGui::EndTable();
    }
}

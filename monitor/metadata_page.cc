#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "metadata_page.h"
#include "theme.h"
#include "widgets.h"

namespace rtm
{
    void MetadataPage::draw(Workspace& workspace, std::vector<std::size_t> const& sorted_rows)
    {
        // Keep row order fixed while edits can change the sort key.
        if (not editing_ or frozen_rows_.size() != sorted_rows.size())
        {
            frozen_rows_ = sorted_rows;
        }
        editing_ = false;
        std::vector<std::size_t> const& rows = frozen_rows_;

        ui::page_header("Curve metadata",
            "Display name, weight and default visibility are stored in each file. Edits show at once in the plot and "
            "the list; Save writes them. The filter and sort of the curve list apply here. "
            "Alt+Up / Alt+Down: same field in the previous / next row.");

        draw_toolbar(workspace, rows);
        handle_row_keys(rows);

        ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit
                              | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
        ImVec2 outer_size(0.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y));
        if (not ImGui::BeginTable("##metadata", 8, flags, outer_size))
        {
            return;
        }
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("##state");
        ImGui::TableSetupColumn("Display name", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Original name", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("Process");
        ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, ui::scaled(70.0f));
        ImGui::TableSetupColumn("Shown by default");
        ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("Format");
        ImGui::TableHeadersRow();

        for (std::size_t index : rows)
        {
            draw_row(workspace, index);
        }
        ImGui::EndTable();
    }

    void MetadataPage::handle_row_keys(std::vector<std::size_t> const& rows)
    {
        int step = 0;
        if (ImGui::Shortcut(ImGuiMod_Alt | ImGuiKey_DownArrow, ImGuiInputFlags_Repeat))
        {
            step = 1;
        }
        else if (ImGui::Shortcut(ImGuiMod_Alt | ImGuiKey_UpArrow, ImGuiInputFlags_Repeat))
        {
            step = -1;
        }
        if (step == 0 or active_field_ == Field::NONE or rows.empty())
        {
            return;
        }

        auto it = std::find(rows.begin(), rows.end(), active_index_);
        if (it == rows.end())
        {
            return;
        }
        std::ptrdiff_t position = (it - rows.begin()) + step;
        position = std::clamp<std::ptrdiff_t>(position, 0, static_cast<std::ptrdiff_t>(rows.size()) - 1);
        focus_index_ = rows[static_cast<std::size_t>(position)];
        focus_field_ = active_field_;
    }

    void MetadataPage::focus_if_requested(std::size_t index, Field field)
    {
        if (focus_field_ == field and focus_index_ == index)
        {
            ImGui::SetKeyboardFocusHere();
            focus_field_ = Field::NONE;
        }
    }

    void MetadataPage::track(std::size_t index, Field field)
    {
        if (ImGui::IsItemActive())
        {
            editing_ = true;
        }
        if (ImGui::IsItemActive() or ImGui::IsItemFocused())
        {
            active_field_ = field;
            active_index_ = index;
        }
    }

    void MetadataPage::draw_toolbar(Workspace& workspace, std::vector<std::size_t> const& rows)
    {
        Editor& editor = workspace.editor();

        char count[64];
        snprintf(count, sizeof(count), "%zu / %zu curves match the filter", rows.size(), workspace.rows().size());
        ImGui::AlignTextToFramePadding();
        ui::muted(count);

        ImGui::SameLine(0.0f, ui::scaled(16.0f));
        ImGui::SetNextItemWidth(ui::scaled(160.0f));
        input_string_with_hint("##prefix", "prefix, e.g. robot/", prefix_);
        ImGui::SameLine();
        char const* prefix_reason = nullptr;
        if (prefix_.empty())
        {
            prefix_reason = "Type a prefix first.";
        }
        else if (rows.empty())
        {
            prefix_reason = "No curve matches the filter.";
        }
        char prefix_tip[96];
        snprintf(prefix_tip, sizeof(prefix_tip), "Prepend the prefix to the %zu curves matching the filter", rows.size());
        if (ui::button("Prefix display names", ui::Look::plain, prefix_reason, prefix_tip))
        {
            apply_prefix(workspace, rows);
        }

        std::size_t dirty = editor.dirty_count();
        char const* save_reason = nullptr;
        if (dirty == 0)
        {
            save_reason = "No unsaved change.";
        }
        ImGui::SameLine(0.0f, ui::scaled(16.0f));
        if (ui::button("Revert all", ui::Look::ghost, save_reason, "Restore every unsaved curve to the metadata in its files"))
        {
            editor.revert();
        }
        ImGui::SameLine();
        if (ui::button("Save", ui::Look::primary, save_reason, "Write the edited metadata into every changed file (Ctrl+S)"))
        {
            editor.save();
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        if (dirty == 0)
        {
            ui::muted("All changes saved");
        }
        else
        {
            char unsaved[64];
            char const* plural = "s";
            if (dirty == 1)
            {
                plural = "";
            }
            snprintf(unsaved, sizeof(unsaved), "%zu curve%s with unsaved changes", dirty, plural);
            ui::dot(ui::Tone::warn);
            ImGui::SameLine();
            ImGui::TextColored(ui::vec(ui::colour::WARN), "%s", unsaved);
        }
    }

    void MetadataPage::draw_row(Workspace& workspace, std::size_t index)
    {
        Editor& editor = workspace.editor();
        CurveInfo& curve = workspace.curves()[index];
        char const* reason = editor.read_only_reason(curve);

        // PushID(index) can collide with TableHeadersRow() column IDs.
        ImGui::PushID(&curve);
        ImGui::TableNextRow();

        ImGui::TableNextColumn();
        float size = ImGui::GetTextLineHeight();
        ImGui::AlignTextToFramePadding();
        ImGui::ColorButton("##color", curve.diff->color(),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoBorder,
                           ImVec2(size, size));
        ImGui::SameLine();
        if (editor.unsaved(curve))
        {
            ui::dot(ui::Tone::warn);
            ImGui::SetItemTooltip("Unsaved changes");
        }
        else
        {
            ui::dot(ui::Tone::idle);
            ImGui::SetItemTooltip("Saved");
        }

        ImGui::TableNextColumn();
        std::string display = curve.diff->display_name();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::begin_greyed(reason);
        focus_if_requested(index, Field::NAME);
        if (input_string_with_hint("##display_name", curve.diff->original_name().c_str(), display))
        {
            editor.set_display_name(curve, display);
        }
        track(index, Field::NAME);
        ui::end_greyed(reason);
        if (ImGui::IsItemActivated())
        {
            workspace.focus(static_cast<int>(index));
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ui::muted(curve.diff->original_name().c_str());

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ui::muted(curve.header.process.c_str());

        ImGui::TableNextColumn();
        int weight = curve.diff->display_weight();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::begin_greyed(reason);
        focus_if_requested(index, Field::WEIGHT);
        if (ImGui::InputInt("##weight", &weight, 0, 0))
        {
            editor.set_display_weight(curve, weight);
        }
        track(index, Field::WEIGHT);
        ui::end_greyed(reason);

        ImGui::TableNextColumn();
        bool shown_by_default = curve.default_visible;
        ui::begin_greyed(reason);
        focus_if_requested(index, Field::SHOWN);
        if (ImGui::Checkbox("##shown_by_default", &shown_by_default))
        {
            editor.set_default_visible(curve, shown_by_default);
        }
        track(index, Field::SHOWN);
        ui::end_greyed(reason);

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        std::vector<std::size_t> files = workspace.files_of(index);
        if (files.size() > 1)
        {
            char fused[48];
            snprintf(fused, sizeof(fused), "[%zu files]", files.size());
            ui::pill(fused, ui::Tone::busy);
            if (ImGui::BeginItemTooltip())
            {
                ImGui::TextUnformatted("Fused curve: edits are saved to each of these files.");
                for (std::size_t f : files)
                {
                    ui::muted(workspace.curves()[f].path.c_str());
                }
                ImGui::EndTooltip();
            }
        }
        else
        {
            std::string file = std::filesystem::path(curve.path).filename().string();
            ui::muted(file.c_str());
            ImGui::SetItemTooltip("%s", curve.path.c_str());
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        char format[32];
        snprintf(format, sizeof(format), "v%u.%u", static_cast<unsigned>(curve.header.major), static_cast<unsigned>(curve.header.minor));
        if (reason != nullptr)
        {
            ui::pill(format, ui::Tone::warn);
            ImGui::SetItemTooltip("%s", reason);
        }
        else
        {
            ui::muted(format);
        }

        ImGui::PopID();
    }

    void MetadataPage::apply_prefix(Workspace& workspace, std::vector<std::size_t> const& rows)
    {
        Editor& editor = workspace.editor();
        for (std::size_t index : rows)
        {
            CurveInfo& curve = workspace.curves()[index];
            if (editor.read_only(curve))
            {
                continue;
            }
            std::string current = curve.diff->display_name();
            if (current.empty())
            {
                current = curve.diff->original_name();
            }
            if (current.rfind(prefix_, 0) == 0)
            {
                continue;
            }
            editor.set_display_name(curve, prefix_ + current);
        }
    }
}

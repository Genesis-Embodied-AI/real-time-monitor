#include <algorithm>
#include <filesystem>
#include <string>

#include "rtm/metadata.h"
#include "rtm/io/file.h"

#include "editor.h"
#include "theme.h"

namespace rtm
{
    namespace
    {
        TickMetadata build_metadata(CurveInfo const& curve)
        {
            TickMetadata meta;
            meta.display_name = curve.diff->display_name();
            meta.default_visibility = curve.default_visible;
            meta.display_weight = curve.diff->display_weight();
            return meta;
        }

        bool same_metadata(TickMetadata const& a, TickMetadata const& b)
        {
            return a.display_name == b.display_name
                and a.default_visibility == b.default_visibility
                and a.display_weight == b.display_weight;
        }
    }

    Editor::Editor(Plot& diff, Plot& up, Log& log)
        : diff_plot_(diff)
        , up_plot_(up)
        , log_(log)
    {
    }

    void Editor::add_curve(std::string const& path, TickHeader const& header,
                           std::shared_ptr<Serie> diff, std::shared_ptr<Serie> up,
                           bool default_visible)
    {
        CurveInfo curve;
        curve.path = path;
        curve.header = header;
        curve.diff = std::move(diff);
        curve.up = std::move(up);
        curve.default_visible = default_visible;
        curve.saved = build_metadata(curve);
        curve.baseline = curve.saved;
        curves_.push_back(std::move(curve));
    }

    bool Editor::save_curve(CurveInfo& curve, int64_t repair_at)
    {
        std::string file_name = std::filesystem::path(curve.path).filename().string();
        auto fail = [&](std::string const& reason)
        {
            save_errors_.push_back(file_name + ": " + reason);
            log_.error(file_name + ": metadata not saved: " + reason);
            return false;
        };

        if (repair_at == 0 and curve.header.sentinel_pos == 0)
        {
            return fail("the recording has no end marker: parsing stopped on an unrecognized or truncated command.");
        }

        File file(curve.path);
        std::error_code ec = file.open(access::Mode::READ_WRITE);
        if (ec)
        {
            return fail(ec.message());
        }
        if (repair_at > 0)
        {
            ec = repair_sentinel(file, repair_at);
            if (ec)
            {
                return fail("end-of-stream marker not repaired: " + ec.message());
            }
            curve.header.sentinel_pos = repair_at;
            log_.info(file_name + ": end-of-stream marker repaired.");
        }

        ec = save_metadata(file, curve.header, build_metadata(curve));
        if (ec)
        {
            return fail(ec.message());
        }
        curve.dirty = false;
        curve.saved = build_metadata(curve);
        log_.info(file_name + ": metadata saved.");
        return true;
    }

    std::vector<std::size_t> Editor::rows() const
    {
        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < curves_.size(); ++i)
        {
            bool first = true;
            for (std::size_t r : result)
            {
                if (curves_[r].diff == curves_[i].diff)
                {
                    first = false;
                    break;
                }
            }
            if (first)
            {
                result.push_back(i);
            }
        }
        return result;
    }

    std::vector<std::size_t> Editor::files_of(CurveInfo const& curve) const
    {
        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < curves_.size(); ++i)
        {
            if (curves_[i].diff == curve.diff)
            {
                result.push_back(i);
            }
        }
        return result;
    }

    bool Editor::unsaved(CurveInfo const& curve) const
    {
        for (auto const& other : curves_)
        {
            if (other.diff == curve.diff and other.dirty)
            {
                return true;
            }
        }
        return false;
    }

    void Editor::mark_dirty(CurveInfo const& curve)
    {
        bool default_visible = curve.default_visible;
        for (auto& other : curves_)
        {
            if (other.diff == curve.diff)
            {
                other.dirty = true;
                other.default_visible = default_visible;
            }
        }
    }

    void Editor::save_all()
    {
        pending_repairs_.clear();
        save_errors_.clear();
        std::vector<bool> unsaved_files(curves_.size(), false);
        for (std::size_t i = 0; i < curves_.size(); ++i)
        {
            unsaved_files[i] = unsaved(curves_[i]);
        }
        for (std::size_t i = 0; i < curves_.size(); ++i)
        {
            if (not unsaved_files[i])
            {
                continue;
            }
            auto& curve = curves_[i];
            int64_t eof_pos = curve.header.needs_sentinel_repair();
            if (eof_pos)
            {
                pending_repairs_.push_back({static_cast<int>(i), eof_pos});
            }
            else
            {
                save_curve(curve, 0);
            }
        }
        update_baselines();
    }

    void Editor::update_baselines()
    {
        for (std::size_t i : rows())
        {
            if (unsaved(curves_[i]))
            {
                continue;
            }
            TickMetadata current = build_metadata(curves_[i]);
            for (std::size_t f : files_of(curves_[i]))
            {
                curves_[f].baseline = current;
            }
        }
    }

    void Editor::draw_repair_modal()
    {
        if (not pending_repairs_.empty())
        {
            ImGui::OpenPopup("File Repair Required");
        }

        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(ui::scaled(520.0f), 0.0f), ImGuiCond_Appearing);

        if (ImGui::BeginPopupModal("File Repair Required", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextWrapped(
                "The following file(s) are missing the end-of-stream sentinel "
                "(possibly due to a power failure or crash). A sentinel must be "
                "appended before metadata can be saved. This modifies the files.");

            ImGui::Spacing();
            for (auto const& pending : pending_repairs_)
            {
                auto const& curve = curves_[static_cast<std::size_t>(pending.idx)];
                ImGui::BulletText("%s",
                                  std::filesystem::path(curve.path).filename().c_str());
            }
            ImGui::Spacing();

            if (ImGui::Button("Repair & Save", ImVec2(ui::scaled(140.0f), 0.0f)))
            {
                for (auto const& pending : pending_repairs_)
                {
                    save_curve(curves_[static_cast<std::size_t>(pending.idx)], pending.eof_pos);
                }
                pending_repairs_.clear();
                update_baselines();
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel", ImVec2(ui::scaled(120.0f), 0.0f)))
            {
                pending_repairs_.clear();
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void Editor::draw_error_modal()
    {
        if (not save_errors_.empty())
        {
            ImGui::OpenPopup("Save Failed");
        }

        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(ui::scaled(520.0f), 0.0f), ImGuiCond_Appearing);

        if (ImGui::BeginPopupModal("Save Failed", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextWrapped(
                "The following file(s) could not be saved. Check permissions "
                "and that the files still exist on disk.");

            ImGui::Spacing();
            for (auto const& msg : save_errors_)
            {
                ImGui::BulletText("%s", msg.c_str());
            }
            ImGui::Spacing();

            if (ImGui::Button("OK", ImVec2(ui::scaled(120.0f), 0.0f)))
            {
                save_errors_.clear();
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void Editor::set_display_name(CurveInfo& curve, std::string const& name)
    {
        curve.diff->set_display_name(name);
        curve.up->set_display_name(name);
        mark_dirty(curve);
    }

    void Editor::set_display_weight(CurveInfo& curve, int32_t weight)
    {
        curve.diff->set_display_weight(weight);
        curve.up->set_display_weight(weight);
        diff_plot_.sort_series();
        up_plot_.sort_series();
        mark_dirty(curve);
    }

    void Editor::set_default_visible(CurveInfo& curve, bool visible)
    {
        curve.default_visible = visible;
        mark_dirty(curve);
    }

    bool Editor::read_only(CurveInfo const& curve) const
    {
        return curve.header.major < PROTOCOL_MAJOR;
    }

    char const* Editor::read_only_reason(CurveInfo const& curve) const
    {
        if (read_only(curve))
        {
            return "Format v1 has no metadata footer. Migrate the file to v2 to edit it.";
        }
        return nullptr;
    }

    std::size_t Editor::dirty_count() const
    {
        std::size_t count = 0;
        for (std::size_t i : rows())
        {
            if (unsaved(curves_[i]))
            {
                ++count;
            }
        }
        return count;
    }

    void Editor::save()
    {
        save_all();
    }

    void Editor::revert()
    {
        for (std::size_t i : rows())
        {
            CurveInfo& curve = curves_[i];
            if (not unsaved(curve))
            {
                continue;
            }
            TickMetadata const baseline = curve.baseline;
            curve.diff->set_display_name(baseline.display_name);
            curve.up->set_display_name(baseline.display_name);
            curve.diff->set_display_weight(baseline.display_weight);
            curve.up->set_display_weight(baseline.display_weight);
            for (std::size_t f : files_of(curve))
            {
                CurveInfo& file = curves_[f];
                file.default_visible = baseline.default_visibility != 0;
                // A partial save can leave a file dirty after revert.
                file.dirty = not same_metadata(file.saved, baseline);
            }
        }
        diff_plot_.sort_series();
        up_plot_.sort_series();
        log_.info("Unsaved metadata changes reverted.");
    }

    void Editor::draw_modals()
    {
        draw_repair_modal();
        draw_error_modal();
    }
}

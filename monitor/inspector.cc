#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>

#include <implot.h>

#include "activity.h"
#include "background.h"
#include "inspector.h"
#include "theme.h"
#include "widgets.h"

using namespace std::chrono;

namespace rtm
{
    namespace
    {
        double period_from(Serie const& serie, double x)
        {
            bool any = false;
            double first = 0;
            double last = 0;
            serie.for_each_segment([&](MinMaxPyramid const& data)
            {
                auto const& points = data.points();
                if (points.empty())
                {
                    return;
                }
                if (not any)
                {
                    first = points.front().x;
                    any = true;
                }
                last = points.back().x;
            });
            if (not any)
            {
                return 0;
            }
            return serie.period_at(std::clamp(x, first, last));
        }

        void duration_cell(Statistics const& stats, double value)
        {
            if (not stats.valid)
            {
                right_aligned_text("-");
                return;
            }
            char buf[32];
            format_duration(buf, sizeof(buf), milliseconds_f{value});
            right_aligned_text(buf);
        }

        void late_cell(Statistics const& stats)
        {
            if (not stats.valid or not stats.has_deadline)
            {
                right_aligned_text("-");
                return;
            }
            double ratio = 0;
            if (stats.count > 0)
            {
                ratio = 100.0 * static_cast<double>(stats.late) / static_cast<double>(stats.count);
            }
            char buf[64];
            snprintf(buf, sizeof(buf), "%zu (%.3f%%)", stats.late, ratio);
            if (stats.late > 0)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::colour::BAD);
            }
            right_aligned_text(buf);
            if (stats.late > 0)
            {
                ImGui::PopStyleColor();
            }
        }

        void label_cell(char const* label)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("%s", label);
        }
    }

    bool Inspector::Request::operator==(Request const& other) const
    {
        return curve == other.curve
            and begin == other.begin
            and end == other.end
            and late_factor == other.late_factor
            and overrun_factor == other.overrun_factor;
    }

    void Inspector::update_statistics(Workspace& workspace)
    {
        if (take_result(future_, result_, workspace.log(), "Computing statistics"))
        {
            has_result_ = true;
        }

        Request request;
        request.curve = workspace.focused;
        request.begin = workspace.x_min;
        request.end = workspace.x_max;
        if (whole_run_)
        {
            request.begin = std::numeric_limits<double>::lowest();
            request.end = std::numeric_limits<double>::max();
        }
        request.late_factor = workspace.plot(Kind::PERIOD).deadline_factor();
        request.overrun_factor = workspace.plot(Kind::BUSY).deadline_factor();
        wanted_ = request;

        if (future_.valid() or ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            return;
        }
        if (requested_once_ and request == requested_)
        {
            return;
        }
        requested_ = request;
        requested_once_ = true;

        if (not workspace.has_focus())
        {
            return;
        }

        std::size_t index = static_cast<std::size_t>(request.curve);
        std::shared_ptr<Serie> diff = workspace.serie(index, Kind::PERIOD);
        std::shared_ptr<Serie> up = workspace.serie(index, Kind::BUSY);
        future_ = std::async(std::launch::async, [diff, up, request]()
        {
            Result result;
            result.request = request;
            result.period = analyse(*diff, request.begin, request.end, request.late_factor);
            result.busy = analyse(*up, request.begin, request.end, request.overrun_factor);
            rtm::request_redraw();
            return result;
        });
    }

    void Inspector::draw(Workspace& workspace)
    {
        update_statistics(workspace);

        CurveInfo* curve = workspace.focused_curve();
        if (curve == nullptr)
        {
            ImGui::TextDisabled("Click a curve in the list or in the plot to inspect it.");
            return;
        }

        draw_header(workspace, *curve);
        ImGui::Spacing();
        draw_statistics(workspace);
        ImGui::Spacing();
        draw_metadata(workspace, *curve);
    }

    void Inspector::draw_header(Workspace& workspace, CurveInfo const& curve)
    {
        float size = ImGui::GetTextLineHeight();
        ImGui::ColorButton("##color", curve.diff->color(),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoBorder,
                           ImVec2(size, size));
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ui::heading(curve.diff->name().c_str());
        if (curve.diff->segment_count() > 1)
        {
            ImGui::TextDisabled("Fused from %zu snippets", curve.diff->segment_count());
        }
        else
        {
            ImGui::TextDisabled("%s", std::filesystem::path(curve.path).filename().string().c_str());
        }
        ImGui::TextDisabled("Process: %s", curve.header.process.c_str());
        ImGui::PopTextWrapPos();

        double period = period_from(*curve.diff, workspace.x_min);
        if (period > 0)
        {
            char period_buf[32];
            format_duration(period_buf, sizeof(period_buf), milliseconds_f{period});
            ImGui::TextDisabled("Declared period %s (%.0f Hz)", period_buf, 1000.0 / period);
        }
        else
        {
            ImGui::TextDisabled("No declared period: no deadline");
        }
    }

    void Inspector::draw_statistics(Workspace& workspace)
    {
        ImGui::Spacing();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Statistics");
        ui::Choice<bool> const ranges[] = {
            {false, "Window", "The visible time window"},
            {true, "Whole run", "Every sample of the curve"},
        };
        ui::segmented("##range", ranges, whole_run_);

        bool current = has_result_ and result_.request.curve == workspace.focused;
        bool fresh = current and result_.request == wanted_;
        if (future_.valid() or not fresh)
        {
            ImGui::SameLine();
            ui::pill("computing", ui::Tone::busy);
        }
        if (not current)
        {
            return;
        }
        if (not fresh)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ImGui::GetStyle().DisabledAlpha);
        }

        Statistics const& period = result_.period.stats;
        Statistics const& busy = result_.busy.stats;

        if (ImGui::BeginTable("##statistics", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Period", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Busy", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableHeadersRow();

            label_cell("samples");
            ImGui::TableSetColumnIndex(1);
            char count[32];
            snprintf(count, sizeof(count), "%zu", period.count);
            right_aligned_text(count);
            ImGui::TableSetColumnIndex(2);
            snprintf(count, sizeof(count), "%zu", busy.count);
            right_aligned_text(count);

            label_cell("min");
            ImGui::TableSetColumnIndex(1);
            duration_cell(period, period.min);
            ImGui::TableSetColumnIndex(2);
            duration_cell(busy, busy.min);

            label_cell("mean");
            ImGui::TableSetColumnIndex(1);
            duration_cell(period, period.average);
            ImGui::TableSetColumnIndex(2);
            duration_cell(busy, busy.average);

            label_cell("std dev");
            ImGui::TableSetColumnIndex(1);
            duration_cell(period, period.standard_deviation);
            ImGui::TableSetColumnIndex(2);
            duration_cell(busy, busy.standard_deviation);

            struct Quantile
            {
                char const* label;
                double Distribution::* value;
            };
            Quantile const quantiles[] = {
                {"p50", &Distribution::p50},
                {"p99", &Distribution::p99},
                {"p99.9", &Distribution::p999},
                {"p99.99", &Distribution::p9999},
            };
            for (Quantile const& quantile : quantiles)
            {
                label_cell(quantile.label);
                ImGui::TableSetColumnIndex(1);
                duration_cell(period, result_.period.*quantile.value);
                ImGui::TableSetColumnIndex(2);
                duration_cell(busy, result_.busy.*quantile.value);
            }

            label_cell("max");
            ImGui::TableSetColumnIndex(1);
            duration_cell(period, period.max);
            ImGui::TableSetColumnIndex(2);
            duration_cell(busy, busy.max);

            label_cell("worst");
            Kind kinds[] = {Kind::PERIOD, Kind::BUSY};
            for (Kind kind : kinds)
            {
                Distribution const* source = &result_.period;
                int column = 1;
                if (kind == Kind::BUSY)
                {
                    source = &result_.busy;
                    column = 2;
                }
                ImGui::TableSetColumnIndex(column);
                ImGui::PushID(column);
                char const* reason = nullptr;
                if (not source->stats.valid)
                {
                    reason = "No sample in the window.";
                }
                char tooltip[96];
                snprintf(tooltip, sizeof(tooltip), "Zoom on the largest %s sample, at %.3f s", kind_name(kind), source->worst.x);
                ui::align_right(ImGui::CalcTextSize("Jump").x + ui::scaled(14.0f));
                if (ui::small_button("Jump", ui::Look::ghost, reason, tooltip))
                {
                    std::shared_ptr<Serie> const& serie = workspace.serie(static_cast<std::size_t>(workspace.focused), kind);
                    workspace.zoom_on(kind, source->worst, serie->period_at(source->worst.x));
                }
                ImGui::PopID();
            }

            label_cell("late");
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Samples above the late (Period) or overrun (Busy) multiple of the declared period");
            }
            ImGui::TableSetColumnIndex(1);
            late_cell(period);
            ImGui::TableSetColumnIndex(2);
            late_cell(busy);

            ImGui::EndTable();
        }

        if (not period.valid)
        {
            ImGui::TextDisabled("No sample in the window.");
        }
        else
        {
            draw_histogram(workspace);
        }
        if (not fresh)
        {
            ImGui::PopStyleVar();
        }
    }

    void Inspector::draw_histogram(Workspace& workspace)
    {
        ImGui::Spacing();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Distribution");
        ImGui::SameLine();
        ui::Choice<Kind> const kinds[] = {
            {Kind::PERIOD, "Period", "Histogram of the periods"},
            {Kind::BUSY, "Busy", "Histogram of the busy times"},
        };
        ui::segmented("##histogram_kind", kinds, histogram_kind_);

        Distribution const* distribution = &result_.period;
        if (histogram_kind_ == Kind::BUSY)
        {
            distribution = &result_.busy;
        }
        if (distribution->edges.size() < 2)
        {
            ui::muted("No sample above 0: nothing to draw on a log scale.");
            return;
        }
        if (distribution->not_positive > 0)
        {
            char note[96];
            snprintf(note, sizeof(note), "%zu samples at 0 are not drawn on the log scale.", distribution->not_positive);
            ui::muted(note);
        }

        ImPlotFlags flags = ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus
                          | ImPlotFlags_NoBoxSelect | ImPlotFlags_NoMouseText;
        if (not ImPlot::BeginPlot("##histogram", ImVec2(-1.0f, ui::scaled(150.0f)), flags))
        {
            return;
        }
        double x_to_seconds = 0.001;
        ImPlot::SetupAxes(nullptr, nullptr, ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupAxisScale(ImAxis_X1, ImPlotScale_Log10);
        ImPlot::SetupAxisScale(ImAxis_Y1, ImPlotScale_Log10);
        ImPlot::SetupAxisFormat(ImAxis_X1, time_formatter, &x_to_seconds);
        ImPlot::SetupAxisFormat(ImAxis_Y1, "%.0f");

        // Zero is invalid on a log axis. Use 0.5 for empty bins.
        std::vector<double> counts = distribution->counts;
        for (double& count : counts)
        {
            count = std::max(count, 0.5);
        }
        CurveInfo const& curve = workspace.curves()[static_cast<std::size_t>(workspace.focused)];
        ImVec4 color = curve.diff->color();
        ImPlot::SetNextFillStyle(color, 0.5f);
        ImPlot::SetNextLineStyle(color);
        ImPlot::PlotStairs("##counts", distribution->edges.data(), counts.data(), static_cast<int>(counts.size()),
                           ImPlotStairsFlags_Shaded);

        struct Mark
        {
            char const* label;
            double value;
            ImU32 colour;
        };
        std::vector<Mark> marks = {
            {"p50", distribution->p50, ui::colour::MUTED},
            {"p99", distribution->p99, ui::colour::WARN},
            {"max", distribution->stats.max, ui::colour::INK},
        };
        std::shared_ptr<Serie> const& serie = workspace.serie(static_cast<std::size_t>(workspace.focused), histogram_kind_);
        double deadline = period_from(*serie, result_.request.begin) * workspace.plot(histogram_kind_).deadline_factor();
        if (deadline > 0)
        {
            marks.push_back({"deadline", deadline, ui::colour::BAD});
        }
        for (Mark const& mark : marks)
        {
            ImPlot::SetNextLineStyle(ui::vec(mark.colour));
            ImPlot::PlotInfLines(mark.label, &mark.value, 1);
            ImPlot::TagX(mark.value, ui::vec(mark.colour), "%s", mark.label);
        }
        ImPlot::EndPlot();
    }

    void Inspector::draw_metadata(Workspace& workspace, CurveInfo& curve)
    {
        ImGui::Spacing();
        if (not ImGui::CollapsingHeader("File metadata", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }

        Editor& editor = workspace.editor();
        char const* reason = editor.read_only_reason(curve);
        bool read_only = reason != nullptr;
        if (read_only)
        {
            ui::begin_box(ui::Tone::warn);
            ImGui::TextUnformatted(reason);
            ui::end_box();
        }

        std::string display = curve.diff->display_name();
        ui::row("Display name", read_only);
        ui::begin_greyed(reason);
        if (input_string_with_hint("##display_name", curve.diff->original_name().c_str(), display))
        {
            editor.set_display_name(curve, display);
        }
        ui::end_greyed(reason);

        int weight = curve.diff->display_weight();
        ui::row("Weight", read_only);
        ui::begin_greyed(reason);
        if (ImGui::InputInt("##weight", &weight, 1, 10))
        {
            editor.set_display_weight(curve, weight);
        }
        ui::end_greyed(reason);
        if (not read_only)
        {
            ImGui::SetItemTooltip("Curves with a higher weight are drawn on top");
        }

        bool shown_by_default = curve.default_visible;
        ui::row("Shown by default", read_only);
        ui::begin_greyed(reason);
        if (ImGui::Checkbox("##shown_by_default", &shown_by_default))
        {
            editor.set_default_visible(curve, shown_by_default);
        }
        ui::end_greyed(reason);

        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Original name: %s", curve.diff->original_name().c_str());
        ImGui::TextDisabled("Process: %s", curve.header.process.c_str());
        std::vector<std::size_t> files = workspace.files_of(static_cast<std::size_t>(workspace.focused));
        if (files.size() > 1)
        {
            ImGui::TextDisabled("Fused from %zu files: edits are saved to each of them.", files.size());
            if (ImGui::TreeNode("##files", "Files (%zu)", files.size()))
            {
                for (std::size_t f : files)
                {
                    std::string const& path = workspace.curves()[f].path;
                    ImGui::TextDisabled("%s", std::filesystem::path(path).filename().string().c_str());
                    ImGui::SetItemTooltip("%s", path.c_str());
                }
                ImGui::TreePop();
            }
        }
        else
        {
            ImGui::TextDisabled("File: %s", std::filesystem::path(curve.path).filename().string().c_str());
            ImGui::SetItemTooltip("%s", curve.path.c_str());
        }
        ImGui::TextDisabled("Format: v%u.%u", static_cast<unsigned>(curve.header.major), static_cast<unsigned>(curve.header.minor));
        ImGui::PopTextWrapPos();

        std::size_t dirty = editor.dirty_count();
        char const* save_reason = nullptr;
        if (dirty == 0)
        {
            save_reason = "No unsaved change";
        }
        if (ui::button("Save", ui::Look::primary, save_reason, "Write the edited metadata into every changed file (Ctrl+S)"))
        {
            editor.save();
        }
        ImGui::SameLine();
        if (dirty == 0)
        {
            ImGui::TextDisabled("All changes saved");
        }
        else
        {
            char const* plural = "s";
            if (dirty == 1)
            {
                plural = "";
            }
            ImGui::TextColored(ui::vec(ui::colour::WARN), "%zu curve%s with unsaved changes", dirty, plural);
        }
    }
}

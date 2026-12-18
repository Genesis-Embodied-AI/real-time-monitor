#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <imgui_internal.h>

#include "activity.h"
#include "background.h"
#include "curve_list.h"
#include "envelope.h"
#include "theme.h"
#include "widgets.h"

namespace rtm
{
    namespace
    {
        constexpr float MAX_COLUMN_WIDTH = 58.0f;
        constexpr float SPARK_COLUMN_WIDTH = 36.0f;
        constexpr float LATE_COLUMN_WIDTH = 30.0f;
        constexpr float MIN_NAME_WIDTH = 160.0f;
        constexpr std::size_t SPARK_COLUMNS = 40;

        std::vector<float> sparkline(Serie const& serie)
        {
            std::vector<float> values;
            double first;
            double last;
            if (not time_span(serie, first, last))
            {
                return values;
            }
            std::vector<EnvelopeColumn> envelope = max_envelope(serie, first, last, SPARK_COLUMNS);
            double highest = 0;
            for (EnvelopeColumn const& column : envelope)
            {
                if (column.valid)
                {
                    highest = std::max(highest, column.worst.y);
                }
            }
            for (EnvelopeColumn const& column : envelope)
            {
                float value = 0.0f;
                if (column.valid and highest > 0)
                {
                    value = static_cast<float>(column.worst.y / highest);
                }
                values.push_back(value);
            }
            return values;
        }

        std::string curve_key(std::size_t index)
        {
            return "curve:" + std::to_string(index);
        }

        std::string group_key(std::string const& name)
        {
            return "group:" + name;
        }

        bool less_ignore_case(std::string const& a, std::string const& b)
        {
            return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                [](char x, char y)
                {
                    return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
                });
        }

        bool solo_button(bool active, char const* tooltip)
        {
            ui::Look look = ui::Look::ghost;
            if (active)
            {
                look = ui::Look::primary;
            }
            return ui::small_button("S", look, nullptr, tooltip);
        }
    }

    void CurveList::update(Workspace& workspace, bool list_shown)
    {
        update_maxima(workspace);
        update_late_counts(workspace);
        rebuild(workspace);
        handle_shortcuts(workspace, list_shown);
    }

    void CurveList::update_maxima(Workspace const& workspace)
    {
        if (max_period_.size() == workspace.size())
        {
            return;
        }

        auto compute = [](Serie const& serie)
        {
            Maximum result;
            serie.for_each_segment([&result](MinMaxPyramid const& data)
            {
                auto const& points = data.points();
                if (points.empty())
                {
                    return;
                }
                std::size_t min_index;
                std::size_t max_index;
                data.extrema(0, points.size(), min_index, max_index);
                if (not result.valid or points[max_index].y > result.point.y)
                {
                    result.valid = true;
                    result.point = points[max_index];
                }
            });
            return result;
        };

        max_period_.clear();
        max_busy_.clear();
        spark_period_.clear();
        spark_busy_.clear();
        for (auto const& curve : workspace.curves())
        {
            max_period_.push_back(compute(*curve.diff));
            max_busy_.push_back(compute(*curve.up));
            spark_period_.push_back(sparkline(*curve.diff));
            spark_busy_.push_back(sparkline(*curve.up));
        }
    }

    bool CurveList::LateRequest::operator==(LateRequest const& other) const
    {
        return kind == other.kind
            and x_min == other.x_min
            and x_max == other.x_max
            and factor == other.factor
            and curves == other.curves;
    }

    void CurveList::update_late_counts(Workspace const& workspace)
    {
        // Not default-constructed: clang decides that before CurveList is complete and refuses it.
        std::pair<LateRequest, LateCounts> finished{LateRequest{}, LateCounts{}};
        if (take_result(late_future_, finished, workspace.log(), "Counting late samples"))
        {
            late_shown_ = finished.first;
            late_ = std::move(finished.second);
        }

        LateRequest request;
        request.kind = workspace.primary_kind();
        request.x_min = workspace.x_min;
        request.x_max = workspace.x_max;
        request.factor = workspace.plot(request.kind).deadline_factor();
        request.curves = workspace.size();
        late_wanted_ = request;
        if (late_future_.valid() or ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            return;
        }
        if (late_requested_once_ and request == late_requested_)
        {
            return;
        }
        late_requested_ = request;
        late_requested_once_ = true;

        std::vector<std::shared_ptr<Serie>> series(workspace.size());
        for (std::size_t index : workspace.rows())
        {
            series[index] = workspace.serie(index, request.kind);
        }
        late_future_ = std::async(std::launch::async, [series = std::move(series), request]()
        {
            LateCounts counts(series.size(), -1);
            for (std::size_t i = 0; i < series.size(); ++i)
            {
                if (series[i] == nullptr)
                {
                    continue;
                }
                Statistics stats = series[i]->compute_statistics(request.x_min, request.x_max, request.factor);
                if (stats.has_deadline)
                {
                    counts[i] = static_cast<long long>(stats.late);
                }
            }
            rtm::request_redraw();
            return std::make_pair(request, std::move(counts));
        });
    }

    void CurveList::draw_sparkline(Workspace const& workspace, std::size_t index)
    {
        std::vector<std::vector<float>> const* sparks = &spark_period_;
        if (workspace.primary_kind() == Kind::BUSY)
        {
            sparks = &spark_busy_;
        }
        float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        float height = ImGui::GetTextLineHeight();
        ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(width, height));
        if (index >= sparks->size() or (*sparks)[index].size() < 2)
        {
            return;
        }
        std::vector<float> const& values = (*sparks)[index];
        std::vector<ImVec2> points;
        points.reserve(values.size());
        float step = width / static_cast<float>(values.size() - 1);
        float bottom = origin.y + height;
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            points.emplace_back(origin.x + step * static_cast<float>(i), bottom - values[i] * height);
        }
        ImVec4 colour = workspace.curves()[index].diff->color();
        ImGui::GetWindowDrawList()->AddPolyline(points.data(), static_cast<int>(points.size()),
                                                ImGui::ColorConvertFloat4ToU32(colour), ImDrawFlags_None, 1.0f);
        ImGui::SetItemTooltip("Whole run, largest sample per slice");
    }

    CurveList::Maximum const& CurveList::maximum(Workspace const& workspace, std::size_t index) const
    {
        if (workspace.primary_kind() == Kind::BUSY)
        {
            return max_busy_[index];
        }
        return max_period_[index];
    }

    bool CurveList::matches(Workspace const& workspace, std::size_t index) const
    {
        if (filter_.empty())
        {
            return true;
        }
        CurveInfo const& curve = workspace.curves()[index];
        if (contains_ignore_case(curve.diff->name(), filter_)
            or contains_ignore_case(curve.diff->original_name(), filter_)
            or contains_ignore_case(curve.header.process, filter_))
        {
            return true;
        }
        for (std::size_t file : workspace.files_of(index))
        {
            std::string name = std::filesystem::path(workspace.curves()[file].path).filename().string();
            if (contains_ignore_case(name, filter_))
            {
                return true;
            }
        }
        return false;
    }

    void CurveList::rebuild(Workspace const& workspace)
    {
        ordered_.clear();
        for (std::size_t i : workspace.rows())
        {
            if (matches(workspace, i))
            {
                ordered_.push_back(i);
            }
        }

        auto const& curves = workspace.curves();
        auto by_name = [&curves](std::size_t a, std::size_t b)
        {
            return less_ignore_case(curves[a].diff->name(), curves[b].diff->name());
        };

        if (sort_ == Sort::NAME)
        {
            std::stable_sort(ordered_.begin(), ordered_.end(), by_name);
        }
        else if (sort_ == Sort::WEIGHT)
        {
            std::stable_sort(ordered_.begin(), ordered_.end(),
                [&curves, &by_name](std::size_t a, std::size_t b)
                {
                    int32_t wa = curves[a].diff->display_weight();
                    int32_t wb = curves[b].diff->display_weight();
                    if (wa != wb)
                    {
                        return wa < wb;
                    }
                    return by_name(a, b);
                });
        }
        else
        {
            auto worst = [this, &workspace](std::size_t index)
            {
                Maximum const& m = maximum(workspace, index);
                if (not m.valid)
                {
                    return std::numeric_limits<double>::lowest();
                }
                return m.point.y;
            };
            std::stable_sort(ordered_.begin(), ordered_.end(),
                [&worst, &by_name](std::size_t a, std::size_t b)
                {
                    double wa = worst(a);
                    double wb = worst(b);
                    if (wa != wb)
                    {
                        return wa > wb;
                    }
                    return by_name(a, b);
                });
        }

        groups_.clear();
        for (std::size_t index : ordered_)
        {
            std::string const& process = curves[index].header.process;
            auto it = std::find_if(groups_.begin(), groups_.end(),
                [&process](Group const& g) { return g.name == process; });
            if (it == groups_.end())
            {
                groups_.push_back(Group{process, {}, 0});
                it = std::prev(groups_.end());
            }
            it->members.push_back(index);
            if (workspace.visible(index))
            {
                ++it->shown;
            }
        }
    }

    void CurveList::handle_shortcuts(Workspace& workspace, bool list_shown)
    {
        if (typed('/'))
        {
            focus_filter_ = true;
        }
        if (workspace.page != Page::ANALYZE)
        {
            return;
        }
        if (typed('['))
        {
            focus_step(workspace, -1);
        }
        if (typed(']'))
        {
            focus_step(workspace, 1);
        }
        if (not list_shown)
        {
            return;
        }
        if (typed('a'))
        {
            set_visible(workspace, ordered_, true);
        }
        if (typed('A'))
        {
            set_visible(workspace, ordered_, false);
        }
        if (typed('i') or typed('I'))
        {
            invert(workspace, ordered_);
        }

        if (not workspace.has_focus())
        {
            return;
        }
        std::size_t focused = static_cast<std::size_t>(workspace.focused);
        if (std::find(ordered_.begin(), ordered_.end(), focused) == ordered_.end())
        {
            return;
        }
        if (typed('s') or typed('S'))
        {
            toggle_solo(workspace, {focused}, curve_key(focused));
        }
        if (typed('m') or typed('M'))
        {
            workspace.set_visible(focused, not workspace.visible(focused));
        }
    }

    void CurveList::set_visible(Workspace& workspace, std::vector<std::size_t> const& indices, bool visible)
    {
        for (std::size_t index : indices)
        {
            workspace.set_visible(index, visible);
        }
    }

    void CurveList::only(Workspace& workspace, std::vector<std::size_t> const& indices)
    {
        for (std::size_t i = 0; i < workspace.size(); ++i)
        {
            workspace.set_visible(i, false);
        }
        set_visible(workspace, indices, true);
    }

    void CurveList::invert(Workspace& workspace, std::vector<std::size_t> const& indices)
    {
        for (std::size_t index : indices)
        {
            workspace.set_visible(index, not workspace.visible(index));
        }
    }

    void CurveList::toggle_solo(Workspace& workspace, std::vector<std::size_t> const& keep, std::string const& key)
    {
        if (solo_active_ and solo_key_ == key)
        {
            restore(workspace);
            return;
        }

        if (not solo_active_)
        {
            stash_.assign(workspace.size(), false);
            for (std::size_t i = 0; i < workspace.size(); ++i)
            {
                stash_[i] = workspace.visible(i);
            }
        }

        only(workspace, keep);
        solo_active_ = true;
        solo_key_ = key;
    }

    void CurveList::restore(Workspace& workspace)
    {
        std::size_t count = std::min(stash_.size(), workspace.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            workspace.set_visible(i, stash_[i]);
        }
        solo_active_ = false;
        solo_key_.clear();
        stash_.clear();
    }

    void CurveList::focus_step(Workspace& workspace, int step)
    {
        std::vector<std::size_t> shown;
        for (std::size_t index : ordered_)
        {
            if (workspace.visible(index))
            {
                shown.push_back(index);
            }
        }
        if (shown.empty())
        {
            return;
        }

        auto it = std::find(shown.begin(), shown.end(), static_cast<std::size_t>(workspace.focused));
        if (not workspace.has_focus() or it == shown.end())
        {
            workspace.focus(static_cast<int>(shown.front()));
            return;
        }

        std::ptrdiff_t position = (it - shown.begin()) + step;
        std::ptrdiff_t last = static_cast<std::ptrdiff_t>(shown.size()) - 1;
        position = std::clamp<std::ptrdiff_t>(position, 0, last);
        workspace.focus(static_cast<int>(shown[static_cast<std::size_t>(position)]));
    }

    void CurveList::draw(Workspace& workspace)
    {
        if (focus_filter_)
        {
            // The newly focused filter would consume the shortcut's slash.
            ImVector<ImWchar>& queue = ImGui::GetIO().InputQueueCharacters;
            for (int i = queue.Size - 1; i >= 0; --i)
            {
                if (queue[i] == '/')
                {
                    queue.erase(queue.Data + i);
                }
            }
            ImGui::SetKeyboardFocusHere();
            focus_filter_ = false;
        }
        float only_width = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Only").x;
        ImGui::SetNextItemWidth(-(only_width + ImGui::GetStyle().ItemSpacing.x));
        if (input_string_with_hint("##filter", "Filter: name, process, file  ( / )", filter_,
                                   ImGuiInputTextFlags_EscapeClearsAll))
        {
            rebuild(workspace);
            if (only_matches_)
            {
                only(workspace, ordered_);
            }
        }
        ImGui::SameLine();
        char const* only_reason = nullptr;
        if (filter_.empty() and not only_matches_)
        {
            only_reason = "Type a filter first.";
        }
        ui::begin_greyed(only_reason);
        bool only_toggled = ImGui::Checkbox("Only", &only_matches_);
        ui::end_greyed(only_reason);
        if (only_reason == nullptr)
        {
            ImGui::SetItemTooltip("Show only the curves matching the filter, as you type. Untick to show the previous curves again.");
        }
        if (only_toggled)
        {
            if (only_matches_)
            {
                only_stash_.assign(workspace.size(), false);
                for (std::size_t i = 0; i < workspace.size(); ++i)
                {
                    only_stash_[i] = workspace.visible(i);
                }
                only(workspace, ordered_);
            }
            else
            {
                std::size_t count = std::min(only_stash_.size(), workspace.size());
                for (std::size_t i = 0; i < count; ++i)
                {
                    workspace.set_visible(i, only_stash_[i]);
                }
                only_stash_.clear();
            }
        }

        if (solo_active_)
        {
            ui::pill("Solo active", ui::Tone::warn);
            ImGui::SameLine();
            if (ui::small_button("Restore previous", ui::Look::ghost, nullptr, "Show the curves shown before the solo (S)"))
            {
                restore(workspace);
            }
        }

        ImGui::AlignTextToFramePadding();
        char shown[96];
        if (filter_.empty())
        {
            snprintf(shown, sizeof(shown), "%zu / %zu shown", workspace.visible_count(), workspace.rows().size());
        }
        else
        {
            snprintf(shown, sizeof(shown), "%zu / %zu shown, %zu match", workspace.visible_count(), workspace.rows().size(), ordered_.size());
        }
        ui::muted(shown);
        draw_bulk_buttons(workspace);

        ImGui::AlignTextToFramePadding();
        ui::muted("Sort");
        ImGui::SameLine();
        ui::Choice<Sort> const sorts[] = {
            {Sort::WORST, "Worst first", "Largest sample of the whole run in the current view first"},
            {Sort::WEIGHT, "Display weight", "Lowest display weight first"},
            {Sort::NAME, "Name", "Alphabetical"},
        };
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ui::combo("##sort", sorts, sort_))
        {
            rebuild(workspace);
        }

        ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
        ImVec2 outer_size(0.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y));
        ImGuiStyle const& style = ImGui::GetStyle();
        float fixed = ImGui::GetFrameHeight() + ui::scaled(MAX_COLUMN_WIDTH)
                    + ImGui::CalcTextSize("S").x + ui::scaled(14.0f)
                    + style.CellPadding.x * 2.0f * 6.0f + style.ScrollbarSize;
        float available = ImGui::GetContentRegionAvail().x;
        show_late_ = available - fixed - ui::scaled(LATE_COLUMN_WIDTH) >= ui::scaled(MIN_NAME_WIDTH);
        if (show_late_)
        {
            fixed += ui::scaled(LATE_COLUMN_WIDTH);
        }
        show_sparkline_ = show_late_ and available - fixed - ui::scaled(SPARK_COLUMN_WIDTH) >= ui::scaled(MIN_NAME_WIDTH);

        if (ImGui::BeginTable("##curves", 6, flags, outer_size))
        {
            ImGuiTableColumnFlags spark_flags = ImGuiTableColumnFlags_WidthFixed;
            if (not show_sparkline_)
            {
                spark_flags |= ImGuiTableColumnFlags_Disabled;
            }
            ImGuiTableColumnFlags late_flags = ImGuiTableColumnFlags_WidthFixed;
            if (not show_late_)
            {
                late_flags |= ImGuiTableColumnFlags_Disabled;
            }
            ImGui::TableSetupColumn("##visible", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("##curve", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##spark", spark_flags, ui::scaled(SPARK_COLUMN_WIDTH));
            ImGui::TableSetupColumn("##max", ImGuiTableColumnFlags_WidthFixed, ui::scaled(MAX_COLUMN_WIDTH));
            ImGui::TableSetupColumn("##late", late_flags, ui::scaled(LATE_COLUMN_WIDTH));
            ImGui::TableSetupColumn("##solo", ImGuiTableColumnFlags_WidthFixed);

            for (Group const& group : groups_)
            {
                if (group.members.size() == 1)
                {
                    draw_row(workspace, group.members.front());
                }
                else
                {
                    draw_group(workspace, group);
                }
            }

            ImGui::EndTable();
        }

        if (ordered_.empty() and not workspace.rows().empty())
        {
            ImGui::TextDisabled("No curve matches the filter.");
        }
        workspace.focus_moved = false;
    }

    void CurveList::draw_bulk_buttons(Workspace& workspace)
    {
        char show_tip[96];
        snprintf(show_tip, sizeof(show_tip), "Show the %zu curves matching the filter (A)", ordered_.size());
        char hide_tip[96];
        snprintf(hide_tip, sizeof(hide_tip), "Hide the %zu curves matching the filter (Shift+A)", ordered_.size());
        char invert_tip[96];
        snprintf(invert_tip, sizeof(invert_tip), "Invert the %zu curves matching the filter (I)", ordered_.size());
        float spacing = ui::scaled(4.0f);
        auto next_button = [spacing](char const* label)
        {
            float width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
            float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            if (ImGui::GetItemRectMax().x + spacing + width <= right)
            {
                ImGui::SameLine(0.0f, spacing);
            }
        };

        next_button("Show all");
        if (ui::small_button("Show all", ui::Look::plain, nullptr, show_tip))
        {
            set_visible(workspace, ordered_, true);
        }
        next_button("Hide all");
        if (ui::small_button("Hide all", ui::Look::plain, nullptr, hide_tip))
        {
            set_visible(workspace, ordered_, false);
        }
        next_button("Invert");
        if (ui::small_button("Invert", ui::Look::plain, nullptr, invert_tip))
        {
            invert(workspace, ordered_);
        }
    }

    void CurveList::draw_group(Workspace& workspace, Group const& group)
    {
        ImGui::PushID(group.name.c_str());
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        bool all_shown = group.shown == group.members.size();
        bool mixed = group.shown > 0 and not all_shown;
        bool value = all_shown;
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed);
        if (ImGui::Checkbox("##group_visible", &value))
        {
            set_visible(workspace, group.members, not all_shown);
        }
        ImGui::PopItemFlag();

        ImGui::TableSetColumnIndex(1);
        char const* name = group.name.c_str();
        if (group.name.empty())
        {
            name = "(no process)";
        }
        bool open = ImGui::TreeNodeEx("##group", ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_DefaultOpen,
                                      "%s", name);
        ImGui::SameLine();
        char count[48];
        snprintf(count, sizeof(count), "%zu / %zu shown", group.shown, group.members.size());
        ui::muted(count);

        ImGui::TableSetColumnIndex(5);
        std::string key = group_key(group.name);
        if (solo_button(solo_active_ and solo_key_ == key, "Solo this process; again to restore"))
        {
            toggle_solo(workspace, group.members, key);
        }

        if (open)
        {
            for (std::size_t index : group.members)
            {
                draw_row(workspace, index);
            }
        }
        ImGui::PopID();
    }

    void CurveList::draw_row(Workspace& workspace, std::size_t index)
    {
        CurveInfo const& curve = workspace.curves()[index];
        // PushID(index) can collide with TableHeadersRow() column IDs.
        ImGui::PushID(&curve);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        bool visible = workspace.visible(index);
        ImGui::PushStyleColor(ImGuiCol_CheckMark, curve.diff->color());
        if (ImGui::Checkbox("##visible", &visible))
        {
            workspace.set_visible(index, visible);
        }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Show or hide (M)");
        }

        ImGui::TableSetColumnIndex(1);
        bool focused = workspace.focused == static_cast<int>(index);
        if (ImGui::Selectable(curve.diff->label().c_str(), focused, ImGuiSelectableFlags_AllowDoubleClick))
        {
            workspace.focus(static_cast<int>(index));
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                toggle_solo(workspace, {index}, curve_key(index));
            }
        }
        if (focused and workspace.focus_moved and not ImGui::IsItemVisible())
        {
            ImGui::SetScrollHereY(0.5f);
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(curve.diff->label().c_str());
            ImGui::TextDisabled("original name: %s", curve.diff->original_name().c_str());
            ImGui::TextDisabled("process: %s", curve.header.process.c_str());
            std::vector<std::size_t> files = workspace.files_of(index);
            if (files.size() > 1)
            {
                ImGui::TextDisabled("fused from %zu files, nothing drawn between them", files.size());
            }
            else
            {
                ImGui::TextDisabled("file: %s", std::filesystem::path(curve.path).filename().string().c_str());
            }
            ImGui::TextDisabled("Click to focus, double-click to solo");
            ImGui::EndTooltip();
        }

        if (show_sparkline_)
        {
            ImGui::TableSetColumnIndex(2);
            draw_sparkline(workspace, index);
        }

        ImGui::TableSetColumnIndex(3);
        Maximum const& m = maximum(workspace, index);
        if (m.valid)
        {
            Kind kind = workspace.primary_kind();
            double period = workspace.serie(index, kind)->period_at(m.point.x);
            bool late = period > 0 and m.point.y > period * workspace.plot(kind).deadline_factor();
            char value[32];
            snprintf(value, sizeof(value), "%.2f ms", m.point.y);
            if (late)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::colour::BAD);
            }
            right_aligned_text(value);
            if (late)
            {
                ImGui::PopStyleColor();
            }
            if (late)
            {
                ImGui::SetItemTooltip("Largest sample of the run, above the deadline");
            }
            else
            {
                ImGui::SetItemTooltip("Largest sample of the run");
            }
        }

        ImGui::TableSetColumnIndex(4);
        if (show_late_ and index < late_.size() and late_shown_.kind == workspace.primary_kind())
        {
            // The cached count can belong to a previous window or deadline factor.
            bool stale = not (late_shown_ == late_wanted_);
            if (stale)
            {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ImGui::GetStyle().DisabledAlpha);
            }
            char late_text[32];
            if (late_[index] < 0)
            {
                right_aligned_text("-");
                ImGui::SetItemTooltip("No declared period in the window: no deadline");
            }
            else
            {
                snprintf(late_text, sizeof(late_text), "%lld", late_[index]);
                if (late_[index] > 0)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, ui::colour::BAD);
                    right_aligned_text(late_text);
                    ImGui::PopStyleColor();
                }
                else
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, ui::colour::DIM);
                    right_aligned_text(late_text);
                    ImGui::PopStyleColor();
                }
                ImGui::SetItemTooltip("Late samples in the visible window");
            }
            if (stale)
            {
                ImGui::PopStyleVar();
            }
        }

        ImGui::TableSetColumnIndex(5);
        std::string key = curve_key(index);
        if (solo_button(solo_active_ and solo_key_ == key, "Solo (S); again to restore"))
        {
            toggle_solo(workspace, {index}, key);
        }

        ImGui::PopID();
    }
}

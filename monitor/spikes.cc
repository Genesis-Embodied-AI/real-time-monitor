#include <algorithm>
#include <cmath>
#include <cstdio>
#include <implot.h>

#include "activity.h"
#include "background.h"
#include "spikes.h"
#include "theme.h"
#include "widgets.h"

using namespace std::chrono;

namespace rtm
{
    namespace
    {
        constexpr std::size_t BLOCKS_PER_CURVE = 256;
        constexpr std::size_t MAX_SPIKES = 100;
        constexpr std::size_t MEDIAN_SAMPLES = 4096;
        constexpr double MERGE_TOLERANCE_S = 0.005;

        struct Job
        {
            std::size_t curve;
            Kind kind;
            std::shared_ptr<Serie> serie;
            double median;  // Negative until cached.
            double factor;
        };

        struct Range
        {
            MinMaxPyramid const* data;
            std::size_t first;
            std::size_t last;
        };

        // The median is estimated from evenly spaced samples.
        double estimate_median(Serie const& serie)
        {
            std::size_t total = 0;
            serie.for_each_segment([&total](MinMaxPyramid const& data) { total += data.points().size(); });
            if (total == 0)
            {
                return 0;
            }

            std::vector<double> values;
            values.reserve(MEDIAN_SAMPLES + 64);
            serie.for_each_segment([&](MinMaxPyramid const& data)
            {
                auto const& points = data.points();
                if (points.empty())
                {
                    return;
                }
                std::size_t count = std::clamp<std::size_t>(MEDIAN_SAMPLES * points.size() / total, 1, points.size());
                for (std::size_t i = 0; i < count; ++i)
                {
                    values.push_back(points[i * points.size() / count].y);
                }
            });
            auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
            std::nth_element(values.begin(), middle, values.end());
            return *middle;
        }
    }

    bool Spikes::Query::operator==(Query const& other) const
    {
        return view == other.view
            and focused_only == other.focused_only
            and window == other.window
            and deadline == other.deadline
            and late_factor == other.late_factor
            and overrun_factor == other.overrun_factor
            and focused == other.focused
            and visible == other.visible
            and x_min == other.x_min
            and x_max == other.x_max;
    }

    bool Spikes::EventKey::operator<(EventKey const& other) const
    {
        if (curve != other.curve)
        {
            return curve < other.curve;
        }
        if (kind != other.kind)
        {
            return kind < other.kind;
        }
        return x < other.x;
    }

    Spikes::Spike const* Spikes::selected_spike() const
    {
        if (selected_ < 0 or static_cast<std::size_t>(selected_) >= events_.size())
        {
            return nullptr;
        }
        Event const& event = events_[static_cast<std::size_t>(selected_)];
        if (selected_member_ < 0 or static_cast<std::size_t>(selected_member_) >= event.members.size())
        {
            return nullptr;
        }
        return &event.members[static_cast<std::size_t>(selected_member_)];
    }

    Spikes::Query Spikes::current_query(Workspace const& workspace) const
    {
        Query query;
        query.view = workspace.view;
        query.focused_only = focused_only_;
        query.window = window_;
        query.deadline = deadline_;
        query.late_factor = workspace.plot(Kind::PERIOD).deadline_factor();
        query.overrun_factor = workspace.plot(Kind::BUSY).deadline_factor();
        if (focused_only_)
        {
            query.focused = workspace.focused;
        }
        else
        {
            query.visible.resize(workspace.size());
            for (std::size_t i = 0; i < workspace.size(); ++i)
            {
                query.visible[i] = workspace.visible(i);
            }
        }
        if (window_)
        {
            query.x_min = workspace.x_min;
            query.x_max = workspace.x_max;
            bool our_zoom = zoomed_ and workspace.x_min == zoom_x_min_ and workspace.x_max == zoom_x_max_;
            // Stepping through spikes must preserve the original search window.
            if (our_zoom and queried_once_ and queried_.window)
            {
                query.x_min = queried_.x_min;
                query.x_max = queried_.x_max;
            }
        }
        return query;
    }

    void Spikes::update(Workspace& workspace)
    {
        Result result;
        if (take_result(future_, result, workspace.log(), "Ranking spikes"))
        {
            for (auto const& [uid, median] : result.medians)
            {
                medians_[uid] = median;
            }

            int selected = -1;
            int member = 0;
            Spike const* old = selected_spike();
            if (old != nullptr)
            {
                for (std::size_t i = 0; i < result.events.size() and selected < 0; ++i)
                {
                    auto const& members = result.events[i].members;
                    for (std::size_t m = 0; m < members.size(); ++m)
                    {
                        Spike const& candidate = members[m];
                        if (candidate.curve == old->curve and candidate.kind == old->kind and candidate.point.x == old->point.x)
                        {
                            selected = static_cast<int>(i);
                            member = static_cast<int>(m);
                            break;
                        }
                    }
                }
            }
            events_ = std::move(result.events);
            selected_ = selected;
            selected_member_ = member;
        }

        if (shortcuts_enabled())
        {
            if (typed('j') or typed('J'))
            {
                select(workspace, selected_ + 1, 0, true);
            }
            if (typed('k') or typed('K'))
            {
                select(workspace, std::max(0, selected_ - 1), 0, true);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) or ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
            {
                select(workspace, selected_, selected_member_, true);
            }
        }

        if (future_.valid() or ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            return;
        }
        Query query = current_query(workspace);
        if (queried_once_ and query == queried_)
        {
            return;
        }
        queried_ = query;
        queried_once_ = true;
        launch(workspace, query);
    }

    void Spikes::launch(Workspace const& workspace, Query const& query)
    {
        std::vector<Job> jobs;
        auto add = [&](std::size_t curve)
        {
            for (Kind kind : {Kind::PERIOD, Kind::BUSY})
            {
                bool shown = query.view == View::BOTH
                    or (kind == Kind::PERIOD and query.view == View::PERIOD)
                    or (kind == Kind::BUSY and query.view == View::BUSY);
                if (not shown)
                {
                    continue;
                }
                std::shared_ptr<Serie> serie = workspace.serie(curve, kind);
                double median = -1;
                auto it = medians_.find(serie->uid());
                if (it != medians_.end())
                {
                    median = it->second;
                }
                double factor = query.late_factor;
                if (kind == Kind::BUSY)
                {
                    factor = query.overrun_factor;
                }
                jobs.push_back(Job{curve, kind, serie, median, factor});
            }
        };

        if (query.focused_only)
        {
            if (workspace.has_focus())
            {
                add(static_cast<std::size_t>(query.focused));
            }
        }
        else
        {
            for (std::size_t i : workspace.rows())
            {
                if (i < query.visible.size() and query.visible[i])
                {
                    add(i);
                }
            }
        }

        future_ = std::async(std::launch::async, [jobs = std::move(jobs), query]()
        {
            Result result;
            result.query = query;
            std::vector<Spike> candidates;
            for (Job const& job : jobs)
            {
                double median = job.median;
                if (median < 0)
                {
                    median = estimate_median(*job.serie);
                    result.medians.emplace_back(job.serie->uid(), median);
                }

                std::vector<Range> ranges;
                std::size_t total = 0;
                job.serie->for_each_segment([&](MinMaxPyramid const& data)
                {
                    auto const& points = data.points();
                    std::size_t first = 0;
                    std::size_t last = points.size();
                    if (query.window)
                    {
                        auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
                        auto cmp_high = [](double x, Point const& p) { return x < p.x; };
                        first = static_cast<std::size_t>(std::lower_bound(points.begin(), points.end(), query.x_min, cmp_low) - points.begin());
                        last = static_cast<std::size_t>(std::upper_bound(points.begin(), points.end(), query.x_max, cmp_high) - points.begin());
                    }
                    if (first < last)
                    {
                        ranges.push_back(Range{&data, first, last});
                        total += last - first;
                    }
                });

                for (Range const& range : ranges)
                {
                    auto const& points = range.data->points();
                    std::size_t count = range.last - range.first;
                    std::size_t blocks = std::clamp<std::size_t>(BLOCKS_PER_CURVE * count / total, 1, count);
                    auto add_candidate = [&](std::size_t begin, std::size_t end)
                    {
                        std::size_t min_index;
                        std::size_t max_index;
                        range.data->extrema(begin, end, min_index, max_index);

                        Spike spike;
                        spike.curve = job.curve;
                        spike.kind = job.kind;
                        spike.point = points[max_index];
                        spike.median = median;
                        spike.period = job.serie->period_at(spike.point.x);
                        spike.deadline = spike.period * job.factor;
                        if (query.deadline)
                        {
                            if (spike.deadline <= 0)
                            {
                                return;
                            }
                            spike.score = spike.point.y / spike.deadline;
                        }
                        else
                        {
                            spike.score = spike.point.y;
                            if (median > 0)
                            {
                                spike.score = spike.point.y / median;
                            }
                        }
                        candidates.push_back(spike);
                    };

                    auto const& steps = job.serie->periods();
                    auto cmp_low = [](Point const& p, double x) { return p.x < x; };
                    for (std::size_t b = 0; b < blocks; ++b)
                    {
                        std::size_t begin = range.first + count * b / blocks;
                        std::size_t end = range.first + count * (b + 1) / blocks;
                        if (begin >= end)
                        {
                            continue;
                        }
                        if (not query.deadline)
                        {
                            add_candidate(begin, end);
                            continue;
                        }

                        // Across a period change, the largest sample can miss the worst deadline ratio.
                        std::size_t part_begin = begin;
                        for (Point const& step : steps)
                        {
                            if (step.x <= points[begin].x or step.x > points[end - 1].x)
                            {
                                continue;
                            }
                            auto split = std::lower_bound(points.begin() + static_cast<std::ptrdiff_t>(part_begin),
                                                          points.begin() + static_cast<std::ptrdiff_t>(end), step.x, cmp_low);
                            std::size_t part_end = static_cast<std::size_t>(split - points.begin());
                            if (part_end > part_begin)
                            {
                                add_candidate(part_begin, part_end);
                                part_begin = part_end;
                            }
                        }
                        if (part_begin < end)
                        {
                            add_candidate(part_begin, end);
                        }
                    }
                }
            }

            std::sort(candidates.begin(), candidates.end(),
                [](Spike const& a, Spike const& b) { return a.score > b.score; });
            for (Spike const& candidate : candidates)
            {
                Event* joined = nullptr;
                bool duplicate = false;
                for (Event& event : result.events)
                {
                    if (std::abs(event.members.front().point.x - candidate.point.x) > MERGE_TOLERANCE_S)
                    {
                        continue;
                    }
                    for (Spike const& member : event.members)
                    {
                        if (member.curve == candidate.curve and member.kind == candidate.kind)
                        {
                            duplicate = true;
                        }
                    }
                    joined = &event;
                    break;
                }
                if (duplicate)
                {
                    continue;
                }
                if (joined != nullptr)
                {
                    joined->members.push_back(candidate);
                }
                else if (result.events.size() < MAX_SPIKES)
                {
                    result.events.push_back(Event{{candidate}});
                }
            }
            rtm::request_redraw();
            return result;
        });
    }

    void Spikes::select(Workspace& workspace, int event, int member, bool zoom)
    {
        if (events_.empty())
        {
            return;
        }
        event = std::clamp(event, 0, static_cast<int>(events_.size()) - 1);
        auto const& members = events_[static_cast<std::size_t>(event)].members;
        member = std::clamp(member, 0, static_cast<int>(members.size()) - 1);
        selected_ = event;
        selected_member_ = member;
        scroll_to_selected_ = true;

        Spike const& spike = members[static_cast<std::size_t>(member)];
        selected_label_ = workspace.curves()[spike.curve].diff->label();
        workspace.focus(static_cast<int>(spike.curve));
        if (not zoom)
        {
            return;
        }

        workspace.zoom_on(spike.kind, spike.point, spike.period);
        zoomed_ = true;
        zoom_x_min_ = workspace.x_min;
        zoom_x_max_ = workspace.x_max;
    }

    void Spikes::draw_marker(Kind kind, Plot const& plot) const
    {
        Spike const* spike = selected_spike();
        if (spike == nullptr or spike->kind != kind)
        {
            return;
        }
        double y = spike->point.y;
        if (plot.relative())
        {
            if (spike->period <= 0)
            {
                return;
            }
            y = spike->point.y / spike->period;
        }
        constexpr float MARKER_SIZE = 9.0f;
        constexpr float MARKER_WEIGHT = 2.0f;
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, ui::scaled(MARKER_SIZE), ImVec4(0, 0, 0, 0),
                                   ui::scaled(MARKER_WEIGHT), ui::vec(ui::colour::BAD));
        ImPlot::PlotScatter("##selected_spike", &spike->point.x, &y, 1, ImPlotItemFlags_NoFit);
        ImPlot::Annotation(spike->point.x, y, ui::vec(ui::colour::PANEL3),
                           ImVec2(ui::scaled(12.0f), -ui::scaled(12.0f)), true,
                           "#%d %s  %.3f ms", selected_ + 1, selected_label_.c_str(), spike->point.y);
    }

    void Spikes::draw_cells(Workspace& workspace, Spike const& spike, bool both, bool member)
    {
        CurveInfo const& curve = workspace.curves()[spike.curve];

        ImGui::TableNextColumn();
        char time[32];
        format_duration(time, sizeof(time), seconds_f{spike.point.x}, 4);
        ImGui::TextUnformatted(time);

        ImGui::TableNextColumn();
        if (member)
        {
            ImGui::Indent(ui::scaled(12.0f));
        }
        float size = ImGui::GetTextLineHeight();
        ImGui::ColorButton("##color", curve.diff->color(),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoBorder,
                           ImVec2(size, size));
        ImGui::SameLine();
        ImGui::TextUnformatted(curve.diff->label().c_str());
        ImGui::SameLine();
        ui::muted(curve.header.process.c_str());
        if (member)
        {
            ImGui::Unindent(ui::scaled(12.0f));
        }

        if (both)
        {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kind_name(spike.kind));
        }

        ImGui::TableNextColumn();
        char value[32];
        format_duration(value, sizeof(value), milliseconds_f{spike.point.y});
        right_aligned_text(value);

        ImGui::TableNextColumn();
        char ratio[32];
        if (spike.median > 0)
        {
            snprintf(ratio, sizeof(ratio), "%.1fx", spike.point.y / spike.median);
        }
        else
        {
            snprintf(ratio, sizeof(ratio), "-");
        }
        right_aligned_text(ratio);

        ImGui::TableNextColumn();
        if (spike.deadline > 0)
        {
            bool late = spike.point.y > spike.deadline;
            snprintf(ratio, sizeof(ratio), "%.2fx", spike.point.y / spike.deadline);
            if (late)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ui::colour::BAD);
            }
            right_aligned_text(ratio);
            if (late)
            {
                ImGui::PopStyleColor();
            }
        }
        else
        {
            right_aligned_text("-");
        }
    }

    void Spikes::draw(Workspace& workspace)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Top spikes");
        ImGui::SameLine();

        char const* focus_reason = nullptr;
        if (not workspace.has_focus())
        {
            focus_reason = "No curve is focused. Click a curve in the list or in the plot.";
        }
        ui::Choice<bool> const scopes[] = {
            {false, "Shown curves", "Every curve shown in the plot"},
            {true, "Focused curve", "Only the focused curve", focus_reason},
        };
        ui::segmented("##scope", scopes, focused_only_);
        ImGui::SameLine();
        ui::Choice<bool> const ranges[] = {
            {false, "Whole run", "Every sample of the run"},
            {true, "Window", "Only the visible time window"},
        };
        ui::segmented("##range", ranges, window_);
        ImGui::SameLine();
        char const* deadline_reason = workspace.plot(workspace.primary_kind()).deadline_reason();
        ui::Choice<bool> const rankings[] = {
            {false, "x median", "Rank by the ratio to the median of each curve"},
            {true, "Deadline misses", "Rank by the ratio to each curve's deadline: the late or overrun multiple of its declared period",
             deadline_reason},
        };
        ui::segmented("##ranking", rankings, deadline_);

        Spike const* current = selected_spike();
        if (future_.valid())
        {
            ui::pill("computing", ui::Tone::busy);
            ImGui::SameLine();
        }
        if (events_.empty() and not future_.valid())
        {
            if (deadline_)
            {
                ui::muted("No sample with a declared period: show a curve that declares one or rank by x median.");
            }
            else
            {
                ui::muted("No sample: show a curve or widen the window.");
            }
        }
        else if (current != nullptr)
        {
            char status[256];
            snprintf(status, sizeof(status), "Spike %d / %zu: %s, %s, %.3f ms at %.3f s | J / K: next / previous event",
                     selected_ + 1, events_.size(), selected_label_.c_str(), kind_name(current->kind),
                     current->point.y, current->point.x);
            ui::muted(status);
        }
        else
        {
            char hint[160];
            snprintf(hint, sizeof(hint), "J / K: select the next / previous event and zoom to it | peaks within %.0f ms merged",
                     MERGE_TOLERANCE_S * 1000.0);
            ui::muted(hint);
        }

        bool both = workspace.view == View::BOTH;
        int columns = 6;
        if (both)
        {
            columns = 7;
        }

        ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit
                              | ImGuiTableFlags_BordersInnerV;
        ImVec2 outer_size(0.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y));
        if (not ImGui::BeginTable("##spikes", columns, flags, outer_size))
        {
            return;
        }
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("#");
        ImGui::TableSetupColumn("Time");
        ImGui::TableSetupColumn("Curve", ImGuiTableColumnFlags_WidthStretch);
        if (both)
        {
            ImGui::TableSetupColumn("View");
        }
        ImGui::TableSetupColumn("Value");
        ImGui::TableSetupColumn("x median");
        ImGui::TableSetupColumn("x deadline");
        ImGui::TableHeadersRow();

        for (std::size_t i = 0; i < events_.size(); ++i)
        {
            Event const& event = events_[i];
            Spike const& leader = event.members.front();
            if (leader.curve >= workspace.size())
            {
                continue;
            }
            EventKey key{leader.curve, leader.kind, leader.point.x};
            bool expanded = expanded_.count(key) > 0;

            // PushID(index) can collide with TableHeadersRow() column IDs.
            ImGui::PushID(&event);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            char rank[16];
            snprintf(rank, sizeof(rank), "%zu", i + 1);
            bool selected = selected_ == static_cast<int>(i) and selected_member_ == 0;
            ImGuiSelectableFlags select_flags = ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick
                                              | ImGuiSelectableFlags_AllowOverlap;
            if (ImGui::Selectable(rank, selected, select_flags))
            {
                select(workspace, static_cast<int>(i), 0, ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));
            }
            if (selected_ == static_cast<int>(i) and scroll_to_selected_ and not ImGui::IsItemVisible())
            {
                ImGui::SetScrollHereY(0.5f);
            }
            ImGui::SetItemTooltip("Click to focus the curve, double-click or Enter to zoom");

            draw_cells(workspace, leader, both, false);

            if (event.members.size() > 1)
            {
                ImGui::TableSetColumnIndex(2);
                char more[48];
                snprintf(more, sizeof(more), "+%zu curves", event.members.size() - 1);
                ImGui::SameLine();
                ui::align_right(ImGui::CalcTextSize(more).x + ui::scaled(14.0f));
                char tip[128];
                snprintf(tip, sizeof(tip), "Other curves peaking within %.0f ms of this one; click to list them",
                         MERGE_TOLERANCE_S * 1000.0);
                if (ui::small_button(more, ui::Look::ghost, nullptr, tip))
                {
                    if (expanded)
                    {
                        expanded_.erase(key);
                    }
                    else
                    {
                        expanded_.insert(key);
                    }
                }
            }

            if (expanded)
            {
                for (std::size_t m = 1; m < event.members.size(); ++m)
                {
                    Spike const& member = event.members[m];
                    ImGui::PushID(&member);
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    bool member_selected = selected_ == static_cast<int>(i) and selected_member_ == static_cast<int>(m);
                    if (ImGui::Selectable("##member", member_selected, select_flags))
                    {
                        select(workspace, static_cast<int>(i), static_cast<int>(m),
                               ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));
                    }
                    draw_cells(workspace, member, both, true);
                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
        scroll_to_selected_ = false;
    }
}

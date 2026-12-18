#include <algorithm>
#include <limits>
#include <implot.h>
#include <implot_internal.h>

#include "activity.h"
#include "plot.h"

namespace rtm
{
    constexpr double Y_AXIS_MARGIN = 0.05;
    int format_duration(char* buff, int size, seconds_f duration, int precision = 3)
    {
        double seconds = duration.count();
        double abs_val = std::abs(seconds);

        if (abs_val >= 31536000)  // Years (365 days)
        {
            return snprintf(buff, size, "%.*f y", precision, seconds / 31536000);
        }
        else if (abs_val >= 2592000)  // Months (30 days)
        {
            return snprintf(buff, size, "%.*f mo", precision, seconds / 2592000);
        }
        else if (abs_val >= 86400)  // Days
        {
            return snprintf(buff, size, "%.*f d", precision, seconds / 86400);
        }
        else if (abs_val >= 3600)  // Hours
        {
            return snprintf(buff, size, "%.*f h", precision, seconds / 3600);
        }
        else if (abs_val >= 60)  // Minutes
        {
            return snprintf(buff, size, "%.*f min", precision, seconds / 60);
        }
        else if (abs_val >= 1)  // Seconds
        {
            return snprintf(buff, size, "%.*f s", precision, seconds);
        }
        else if (abs_val >= 1e-3)  // Milliseconds
        {
            return snprintf(buff, size, "%.*f ms", precision, seconds * 1e3);
        }
        else if (abs_val >= 1e-6)  // Microseconds
        {
            return snprintf(buff, size, "%.*f us", precision, seconds * 1e6);
        }
        else  // Nanoseconds
        {
            return snprintf(buff, size, "%.*f ns", precision, seconds * 1e9);
        }
    }

    int time_formatter(double value, char* buff, int size, void* user_data)
    {
        double to_seconds = *static_cast<double*>(user_data);
        return format_duration(buff, size, seconds_f{value * to_seconds}, 2);
    }

    Plot::Plot(std::string const& name, std::string const& legend, float deadline_factor)
        : name_{name}
        , legend_{legend}
        , deadline_factor_{deadline_factor}
    {

    }


    void Plot::add_serie(std::shared_ptr<Serie> s, milliseconds_f min_y, milliseconds_f max_y, nanoseconds begin, nanoseconds end, bool visible)
    {
        series_.push_back(std::move(s));
        serie_bounds_.push_back({seconds_f(begin), seconds_f(end), min_y, max_y, visible});
        stats_dirty_ = true;
    }

    bool Plot::compute_visible_limits(double& x_min, double& x_max,
                                      double& y_min, double& y_max) const
    {
        x_min = std::numeric_limits<double>::max();
        x_max = std::numeric_limits<double>::lowest();
        y_min = std::numeric_limits<double>::max();
        y_max = std::numeric_limits<double>::lowest();

        bool any_visible = false;
        for (auto const& b : serie_bounds_)
        {
            if (not b.visible)
            {
                continue;
            }
            any_visible = true;
            x_min = std::min(x_min, b.begin.count());
            x_max = std::max(x_max, b.end.count());
            y_min = std::min(y_min, b.min_y.count());
            y_max = std::max(y_max, b.max_y.count());
        }

        if (not any_visible)
        {
            return false;
        }

        if (y_max <= y_min)
        {
            // Flat-line series (all samples share the same y): expand with a
            // small absolute margin so the curve is still visible on first
            // render instead of sitting on a zero-height axis range.
            constexpr double FLAT_LINE_Y_PAD = 1.0; // milliseconds
            y_min -= FLAT_LINE_Y_PAD;
            y_max += FLAT_LINE_Y_PAD;
        }
        else
        {
            double y_range = y_max - y_min;
            y_min -= y_range * Y_AXIS_MARGIN;
            y_max += y_range * Y_AXIS_MARGIN;
        }
        return true;
    }

    void Plot::sort_series()
    {
        std::vector<std::pair<std::shared_ptr<Serie>, SerieBounds>> zipped;
        zipped.reserve(series_.size());
        for (std::size_t i = 0; i < series_.size(); ++i)
        {
            zipped.emplace_back(std::move(series_[i]), serie_bounds_[i]);
        }

        std::stable_sort(zipped.begin(), zipped.end(),
            [](auto const& a, auto const& b)
            {
                return a.first->display_weight() < b.first->display_weight();
            });

        for (std::size_t i = 0; i < zipped.size(); ++i)
        {
            series_[i]       = std::move(zipped[i].first);
            serie_bounds_[i] = zipped[i].second;
        }
        stats_dirty_ = true;
    }

    void Plot::draw_stats_panel()
    {
        // Handle keyboard toggle (like Ctrl+B)
        if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) and ImGui::IsKeyPressed(ImGuiKey_B))
        {
            show_stats_ = not show_stats_;
        }

        // Get the full available height at the start
        float available_height = ImGui::GetContentRegionAvail().y;

        if (show_stats_)
        {
            ImGui::BeginChild("Sidebar", ImVec2(stats_bar_width, available_height), true);
            ImGui::Text("Statistics");
            if (stats_future_.valid())
            {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "(computing...)");
            }
            ImGui::Separator();

            // Display stats for each series
            for (std::size_t i = 0; i < series_.size(); ++i)
            {
                // Skip hidden curves — showing stats for series the user
                // cannot see on the plot is just noise in the sidebar.
                if (i < serie_bounds_.size() and not serie_bounds_[i].visible)
                {
                    continue;
                }

                Serie const& serie = *series_[i];
                auto stats_it = stats_.find(&serie);
                if (stats_it == stats_.end())
                {
                    continue;
                }
                Statistics const& stats = stats_it->second;

                // Create unique ID by combining name with index
                std::string unique_id = serie.label() + "##" + std::to_string(i);

                ImGui::SetNextItemOpen(true, ImGuiCond_Once);
                if (ImGui::TreeNode(unique_id.c_str()))
                {
                    if (stats.valid)
                    {
                        char buf[32];
                        format_duration(buf, sizeof(buf), milliseconds_f{stats.min});
                        ImGui::Text("Min:     %s", buf);
                        format_duration(buf, sizeof(buf), milliseconds_f{stats.max});
                        ImGui::Text("Max:     %s", buf);
                        format_duration(buf, sizeof(buf), milliseconds_f{stats.average});
                        ImGui::Text("Average: %s", buf);
                        format_duration(buf, sizeof(buf), milliseconds_f{stats.rms});
                        ImGui::Text("RMS:     %s", buf);
                        format_duration(buf, sizeof(buf), milliseconds_f{stats.standard_deviation});
                        ImGui::Text("Std Dev: %s", buf);
                        if (stats.has_deadline)
                        {
                            double ratio = 100.0 * static_cast<double>(stats.late) / static_cast<double>(stats.count);
                            ImVec4 late_color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
                            if (stats.late > 0)
                            {
                                late_color = ImVec4(1.0f, 0.38f, 0.38f, 1.0f);
                            }
                            ImGui::TextColored(late_color, "Late:    %zu (%.3f%%)", stats.late, ratio);
                        }
                    }
                    else
                    {
                        ImGui::TextDisabled("Out of view");
                    }

                    ImGui::TreePop();
                }
            }

            if (series_.empty())
            {
                ImGui::TextDisabled("No series data available");
            }

            ImGui::EndChild();

            // Splitter with toggle button (full height)
            ImGui::SameLine();

            // Toggle button taking full height
            ImGui::Button("<", ImVec2(20, available_height));

            bool is_active  = ImGui::IsItemActive();
            bool is_clicked = ImGui::IsItemClicked();

            // Handle dragging for resize
            if (is_active and ImGui::GetIO().MouseDelta.x != 0.0f)
            {
                was_dragging_stats_bar = true;
                stats_bar_width += ImGui::GetIO().MouseDelta.x;
            }

            // Handle click to toggle (only if we didn't just drag)
            if (is_clicked)
            {
                was_dragging_stats_bar = false;  // Reset on new click
            }
            else if (not is_active and was_dragging_stats_bar)
            {
                // Just released after dragging, don't toggle
                was_dragging_stats_bar = false;
            }
            else if (not is_active and not was_dragging_stats_bar)
            {
                // Released without dragging, toggle the sidebar
                if (ImGui::IsItemDeactivated())
                {
                    show_stats_ = false;
                }
            }

            ImGui::SameLine();
        }
        else
        {
            // Show button when sidebar is hidden (full height)
            if (ImGui::Button(">", ImVec2(20, available_height)))
            {
                show_stats_ = true;
            }
            ImGui::SameLine();
        }
    }

    void Plot::draw()
    {
        if (ImGui::BeginTabItem(name_.c_str()))
        {
            double x_min, x_max, y_min, y_max;
            bool has_visible_limits = compute_visible_limits(x_min, x_max, y_min, y_max);

            // Force a start with the full view (fit to visible series only).
            if (has_visible_limits)
            {
                ImPlot::SetNextAxesLimits(x_min, x_max, y_min, y_max, ImPlotCond_Once);
            }

            if (has_visible_limits and ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImPlot::SetNextAxesLimits(x_min, x_max, y_min, y_max, ImPlotCond_Always);
            }

            // Plot area
            ImGui::BeginChild("PlotRegion", ImVec2(0, -28), true,
                              ImGuiWindowFlags_NoScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse);

            draw_stats_panel();

            is_downsampled_ = false;
            if (ImPlot::BeginPlot("##Plot", ImVec2(-1, -1), ImPlotFlags_Crosshairs))
            {
                double x_to_seconds = 1.0;      // X axis is in seconds
                double y_to_seconds = 0.001;    // Y axis is in milliseconds

                ImPlot::SetupAxisFormat(ImAxis_X1, time_formatter, &x_to_seconds);
                ImPlot::SetupAxisFormat(ImAxis_Y1, time_formatter, &y_to_seconds);

                compute_stats_on_view_update();

                ImPlotCond hide_cond = ImPlotCond_Once;
                if (visibility_request_ != VisibilityRequest::NONE)
                {
                    bool show = (visibility_request_ == VisibilityRequest::SHOW_ALL);
                    for (auto& bounds : serie_bounds_)
                    {
                        bounds.visible = show;
                    }
                    hide_cond = ImPlotCond_Always;
                    visibility_request_ = VisibilityRequest::NONE;
                    stats_dirty_ = true;
                }

                for (std::size_t i = 0; i < series_.size(); ++i)
                {
                    // Legend clicks are applied in EndPlot(): pick them up before drawing.
                    ImPlotItem* item = ImPlot::GetItem(series_[i]->plot_id().c_str());
                    if (item != nullptr and hide_cond == ImPlotCond_Once and item->Show != serie_bounds_[i].visible)
                    {
                        serie_bounds_[i].visible = item->Show;
                        stats_dirty_ = true;
                    }

                    ImPlot::HideNextItem(!serie_bounds_[i].visible, hide_cond);
                    bool downsampled = series_[i]->plot(serie_bounds_[i].visible, envelope_);
                    item = ImPlot::GetItem(series_[i]->plot_id().c_str());
                    serie_bounds_[i].visible = (item == nullptr or item->Show);
                    if (serie_bounds_[i].visible)
                    {
                        series_[i]->plot_deadline(deadline_factor_);
                        series_[i]->plot_misses(deadline_factor_);
                    }
                    if (serie_bounds_[i].visible)
                    {
                        is_downsampled_ |= downsampled;
                    }
                }

                if (ImPlot::IsPlotHovered())
                {
                    constexpr float SNAP_RADIUS_PX = 10.0f;
                    ImVec2 mouse_px = ImGui::GetMousePos();

                    rtm::Serie const* closest_serie = nullptr;
                    Point closest_point{0, 0};
                    float best_distance = std::numeric_limits<float>::max();

                    for (std::size_t i = 0; i < series_.size(); ++i)
                    {
                        if (not serie_bounds_[i].visible)
                        {
                            continue;
                        }

                        Point candidate;
                        if (not series_[i]->find_highest_near(mouse_px, SNAP_RADIUS_PX, candidate))
                        {
                            continue;
                        }

                        ImVec2 candidate_px = ImPlot::PlotToPixels(candidate.x, candidate.y);
                        float dx = candidate_px.x - mouse_px.x;
                        float dy = candidate_px.y - mouse_px.y;
                        float distance = dx * dx + dy * dy;
                        if (distance < best_distance)
                        {
                            best_distance = distance;
                            closest_serie = series_[i].get();
                            closest_point = candidate;
                        }
                    }

                    if (closest_serie != nullptr)
                    {
                        // Seconds keep sample resolution on long runs; the larger unit only helps reading.
                        char x_buf[64];
                        int written = snprintf(x_buf, sizeof(x_buf), "%.6f s", closest_point.x);
                        if (std::abs(closest_point.x) >= 60.0 and written > 0 and written < static_cast<int>(sizeof(x_buf)))
                        {
                            char unit_buf[32];
                            format_duration(unit_buf, sizeof(unit_buf), seconds_f{closest_point.x}, 3);
                            snprintf(x_buf + written, sizeof(x_buf) - static_cast<std::size_t>(written), " (%s)", unit_buf);
                        }
                        char y_buf[32];
                        format_duration(y_buf, sizeof(y_buf), milliseconds_f{closest_point.y}, 3);

                        ImGui::BeginTooltip();
                        ImGui::Text("Serie: %s", closest_serie->label().c_str());
                        ImGui::Separator();
                        ImGui::Text("x: %s", x_buf);
                        ImGui::Text("y: %s", y_buf);

                        double period = closest_serie->period_at(closest_point.x);
                        if (period > 0)
                        {
                            char period_buf[32];
                            format_duration(period_buf, sizeof(period_buf), milliseconds_f{period}, 3);
                            char deadline_buf[32];
                            format_duration(deadline_buf, sizeof(deadline_buf), milliseconds_f{period * deadline_factor_}, 3);
                            ImGui::Text("deadline: %s (%.2f x %s)", deadline_buf, deadline_factor_, period_buf);

                            double ratio = closest_point.y / period;
                            if (closest_point.y > period * deadline_factor_)
                            {
                                ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%.2f x period: late", ratio);
                            }
                            else
                            {
                                ImGui::Text("%.2f x period", ratio);
                            }
                        }
                        ImGui::EndTooltip();

                        ImVec4 no_fill = ImVec4(0, 0, 0, 0);
                        ImPlot::SetNextMarkerStyle(ImPlotMarker_Cross, 12,
                            no_fill, 2.0f, closest_serie->color());
                        ImPlot::PlotScatter("##closest", &closest_point.x, &closest_point.y, 1,
                            ImPlotItemFlags_NoFit);
                    }
                }

                ImPlot::EndPlot();
            }

            ImGui::EndChild();

            draw_status_bar();
            ImGui::EndTabItem();
        }
    }

    void Plot::draw_status_bar()
    {
        ImGui::Separator();
        ImGui::BeginChild("StatusBar", ImVec2(0, 24), false,
                          ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Status:");
        ImGui::SameLine();

        if (is_downsampled_)
        {
            ImVec4 orange = ImVec4(1.0f, 0.6f, 0.0f, 1.0f);
            ImGui::ColorButton("##ds_col", orange,
                               ImGuiColorEditFlags_NoTooltip |
                               ImGuiColorEditFlags_NoBorder);
            ImGui::SameLine();
            ImGui::TextColored(orange, "Downsampled");
        }
        else
        {
            ImVec4 green = ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
            ImGui::ColorButton("##normal_col", green,
                               ImGuiColorEditFlags_NoTooltip |
                               ImGuiColorEditFlags_NoBorder);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "Normal");
        }

        draw_deadline_input();
        draw_visibility_buttons();

        ImGui::EndChild();
    }

    void Plot::draw_deadline_input()
    {
        bool has_periods = false;
        for (auto const& serie : series_)
        {
            if (serie->has_periods())
            {
                has_periods = true;
                break;
            }
        }

        char const* tooltip = "Late when above this multiple of the task period declared by the probe.";
        if (not has_periods)
        {
            tooltip = "No loaded recording declares its task period. A probe declares it with init() and update_period().";
        }

        ImGui::SameLine(0.0f, 24.0f);
        ImGui::BeginDisabled(not has_periods);
        ImGui::TextUnformatted("Deadline:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(60.0f);
        if (ImGui::InputFloat("##deadline_factor", &deadline_factor_, 0.0f, 0.0f, "%.2f"))
        {
            deadline_factor_ = std::max(0.01f, deadline_factor_);
            stats_dirty_ = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("%s", tooltip);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("x declared period");
        ImGui::EndDisabled();
    }

    void Plot::draw_visibility_buttons()
    {
        if (series_.empty())
        {
            return;
        }

        std::size_t visible_count = 0;
        for (auto const& bounds : serie_bounds_)
        {
            if (bounds.visible)
            {
                ++visible_count;
            }
        }

        char counter[64];
        snprintf(counter, sizeof(counter), "%zu / %zu curves shown", visible_count, series_.size());

        ImGuiStyle const& style = ImGui::GetStyle();
        float buttons_width = ImGui::CalcTextSize("Show all").x + ImGui::CalcTextSize("Hide all").x
                            + style.FramePadding.x * 4.0f + style.ItemSpacing.x;
        float total_width = ImGui::CalcTextSize(counter).x + style.ItemSpacing.x + buttons_width;

        ImGui::SameLine(std::max(0.0f, ImGui::GetContentRegionMax().x - total_width));
        ImGui::TextDisabled("%s", counter);
        ImGui::SameLine();

        ImGui::BeginDisabled(visible_count == series_.size());
        if (ImGui::SmallButton("Show all"))
        {
            visibility_request_ = VisibilityRequest::SHOW_ALL;
            rtm::request_redraw();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(visible_count == 0);
        if (ImGui::SmallButton("Hide all"))
        {
            visibility_request_ = VisibilityRequest::HIDE_ALL;
            rtm::request_redraw();
        }
        ImGui::EndDisabled();
    }

    void Plot::compute_stats_on_view_update()
    {
        if (stats_future_.valid() and
            stats_future_.wait_for(0s) == std::future_status::ready)
        {
            stats_ = stats_future_.get();
        }

        auto limits = ImPlot::GetPlotLimits();
        if (not stats_future_.valid() and
            not ImGui::IsMouseDragging(0) and
            (stats_dirty_ or
             limits.X.Min != old_limits_.X.Min or
             limits.X.Max != old_limits_.X.Max))
        {
            old_limits_ = limits;
            stats_dirty_ = false;
            double x_min = limits.X.Min;
            double x_max = limits.X.Max;
            double deadline_factor = deadline_factor_;

            std::vector<std::shared_ptr<Serie>> series;
            for (std::size_t i = 0; i < series_.size(); ++i)
            {
                if (serie_bounds_[i].visible)
                {
                    series.push_back(series_[i]);
                }
            }

            stats_future_ = std::async(std::launch::async,
                [series = std::move(series), x_min, x_max, deadline_factor]()
                {
                    StatisticsMap result;
                    for (auto const& serie : series)
                    {
                        result[serie.get()] = serie->compute_statistics(x_min, x_max, deadline_factor);
                    }
                    rtm::request_redraw();
                    return result;
                });
        }
    }
}

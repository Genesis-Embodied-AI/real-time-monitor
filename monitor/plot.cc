#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <implot.h>

#include "plot.h"
#include "theme.h"

namespace rtm
{
    constexpr double Y_AXIS_MARGIN = 0.05;
    int format_duration(char* buff, int size, seconds_f duration, int precision)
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
    }


    bool Plot::is_visible(Serie const* serie) const
    {
        for (std::size_t i = 0; i < series_.size(); ++i)
        {
            if (series_[i].get() == serie)
            {
                return serie_bounds_[i].visible;
            }
        }
        return false;
    }

    void Plot::set_visible(Serie const* serie, bool visible)
    {
        for (std::size_t i = 0; i < series_.size(); ++i)
        {
            if (series_[i].get() == serie)
            {
                serie_bounds_[i].visible = visible;
                return;
            }
        }
    }

    void Plot::set_deadline_factor(float factor)
    {
        deadline_factor_ = std::max(0.01f, factor);
    }

    bool Plot::has_periods() const
    {
        for (auto const& serie : series_)
        {
            if (serie->has_periods())
            {
                return true;
            }
        }
        return false;
    }

    char const* Plot::deadline_reason() const
    {
        if (has_periods())
        {
            return nullptr;
        }
        return "No curve declares its period. Record with a probe that calls update_period().";
    }

    void Plot::set_scale(bool relative, bool log_y)
    {
        if (relative != relative_ or log_y != log_y_)
        {
            relative_ = relative;
            log_y_ = log_y;
            fit_y_request_ = true;
        }
    }

    double Plot::display_y(Serie const& serie, Point const& point) const
    {
        if (not relative_)
        {
            return point.y;
        }
        double period = serie.period_at(point.x);
        if (period <= 0)
        {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return point.y / period;
    }

    void Plot::zoom_y(double y_min, double y_max)
    {
        zoom_y_request_ = true;
        zoom_y_min_ = y_min;
        zoom_y_max_ = y_max;
    }

    PlotResult Plot::draw(ImVec2 size, double* x_min, double* x_max, Serie const* focused, Pin& pin,
                          std::function<void()> const& overlay)
    {
        PlotResult result;

        double fit_x_min;
        double fit_x_max;
        double y_min;
        double y_max;
        bool has_limits = compute_visible_limits(fit_x_min, fit_x_max, y_min, y_max);

        // Raw millisecond bounds are unsuitable for ratios and log Y.
        bool fit_to_data = relative_ or log_y_;
        if (fit_y_request_ and fit_to_data and not zoom_y_request_)
        {
            ImPlot::SetNextAxisToFit(ImAxis_Y1);
        }

        if (not ImPlot::BeginPlot(name_.c_str(), size, ImPlotFlags_Crosshairs | ImPlotFlags_NoLegend))
        {
            return result;
        }

        double x_to_seconds = 1.0;
        double y_to_seconds = 0.001;
        ImPlot::SetupAxisFormat(ImAxis_X1, time_formatter, &x_to_seconds);
        if (relative_)
        {
            ImPlot::SetupAxisFormat(ImAxis_Y1, "%.2fx");
        }
        else
        {
            ImPlot::SetupAxisFormat(ImAxis_Y1, time_formatter, &y_to_seconds);
        }
        if (log_y_)
        {
            ImPlot::SetupAxisScale(ImAxis_Y1, ImPlotScale_Log10);
        }
        ImPlot::SetupAxisLinks(ImAxis_X1, x_min, x_max);
        // Extreme bounds can overflow ImPlot's time picker.
        constexpr double AXIS_LIMIT = 1e12;
        ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, -AXIS_LIMIT, AXIS_LIMIT);
        ImPlot::SetupAxisLimitsConstraints(ImAxis_Y1, -AXIS_LIMIT, AXIS_LIMIT);

        if (zoom_y_request_)
        {
            double low = zoom_y_min_;
            if (log_y_ and low <= 0)
            {
                low = zoom_y_max_ / 100.0;
            }
            ImPlot::SetupAxisLimits(ImAxis_Y1, low, zoom_y_max_, ImPlotCond_Always);
        }
        else if (has_limits and not fit_to_data)
        {
            ImPlotCond cond = ImPlotCond_Once;
            if (fit_y_request_)
            {
                cond = ImPlotCond_Always;
            }
            ImPlot::SetupAxisLimits(ImAxis_Y1, y_min, y_max, cond);
        }
        zoom_y_request_ = false;
        fit_y_request_ = false;

        std::size_t focused_index = series_.size();
        for (std::size_t i = 0; i < series_.size(); ++i)
        {
            if (not serie_bounds_[i].visible)
            {
                continue;
            }
            if (series_[i].get() == focused)
            {
                focused_index = i;
                continue;
            }
            result.downsampled |= series_[i]->plot(true, relative_, envelope_);
            series_[i]->plot_misses(deadline_factor_, relative_);
        }

        if (focused_index < series_.size())
        {
            constexpr float FOCUSED_LINE_WEIGHT = 2.0f;
            ImPlot::PushStyleVar(ImPlotStyleVar_LineWeight, ui::scaled(FOCUSED_LINE_WEIGHT));
            result.downsampled |= series_[focused_index]->plot(true, relative_, envelope_);
            series_[focused_index]->plot_misses(deadline_factor_, relative_);
            ImPlot::PopStyleVar();
            series_[focused_index]->plot_deadline(deadline_factor_, relative_);
        }

        draw_pin(pin);

        if (ImPlot::IsPlotHovered())
        {
            Point hovered_point{0, 0};
            bool on_curve = false;
            Serie const* hovered = draw_hover_tooltip(pin, hovered_point, on_curve);

            constexpr float CLICK_SLOP_PX = 4.0f;
            ImGuiIO const& io = ImGui::GetIO();
            bool click = ImGui::IsMouseReleased(ImGuiMouseButton_Left)
                and io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < ui::scaled(CLICK_SLOP_PX) * ui::scaled(CLICK_SLOP_PX);
            if (click and io.KeyShift)
            {
                pin.active = hovered != nullptr and on_curve;
                pin.serie = hovered;
                pin.point = hovered_point;
            }
            else if (click and hovered != nullptr)
            {
                result.clicked = hovered;
            }
        }

        if (overlay)
        {
            overlay();
        }

        ImPlot::EndPlot();
        return result;
    }

    namespace
    {
        constexpr float PIN_DASH_PX = 5.0f;
        constexpr float PIN_DASH_PERIOD_PX = 9.0f;

        enum class Edge
        {
            NONE,
            ABOVE,
            BELOW,
        };

        Edge clamp_to_view(double& y, ImPlotRect const& limits)
        {
            if (y > limits.Y.Max)
            {
                y = limits.Y.Max;
                return Edge::ABOVE;
            }
            if (y < limits.Y.Min)
            {
                y = limits.Y.Min;
                return Edge::BELOW;
            }
            return Edge::NONE;
        }

        ImPlotMarker marker_for(Edge edge, ImPlotMarker inside)
        {
            if (edge == Edge::ABOVE)
            {
                return ImPlotMarker_Up;
            }
            if (edge == Edge::BELOW)
            {
                return ImPlotMarker_Down;
            }
            return inside;
        }

        void signed_duration(char* buff, int size, double seconds)
        {
            char abs_buf[32];
            format_duration(abs_buf, sizeof(abs_buf), seconds_f{std::abs(seconds)}, 3);
            char const* sign = "+";
            if (seconds < 0)
            {
                sign = "-";
            }
            snprintf(buff, static_cast<std::size_t>(size), "%s%s", sign, abs_buf);
        }
    }

    bool Plot::owns(Serie const* serie) const
    {
        for (auto const& s : series_)
        {
            if (s.get() == serie)
            {
                return true;
            }
        }
        return false;
    }

    void Plot::draw_pin(Pin const& pin)
    {
        if (not pin.active or pin.serie == nullptr)
        {
            return;
        }
        ImPlotRect limits = ImPlot::GetPlotLimits();
        if (pin.point.x < limits.X.Min or pin.point.x > limits.X.Max)
        {
            return;
        }

        ImVec4 color = pin.serie->color();
        color.w = 0.8f;
        ImU32 color_u32 = ImGui::GetColorU32(color);
        float x = ImPlot::PlotToPixels(pin.point.x, limits.Y.Min).x;
        float top = ImPlot::GetPlotPos().y;
        float bottom = top + ImPlot::GetPlotSize().y;
        ImDrawList* draw_list = ImPlot::GetPlotDrawList();
        ImPlot::PushPlotClipRect();
        for (float y = top; y < bottom; y += ui::scaled(PIN_DASH_PERIOD_PX))
        {
            draw_list->AddLine(ImVec2(x, y), ImVec2(x, std::min(y + ui::scaled(PIN_DASH_PX), bottom)), color_u32, ui::scaled(1.5f));
        }
        ImPlot::PopPlotClipRect();

        // Both plots share the time marker. Only the owning plot marks the sample.
        if (not owns(pin.serie))
        {
            return;
        }
        double y = display_y(*pin.serie, pin.point);
        if (std::isnan(y))
        {
            return;
        }
        Edge edge = clamp_to_view(y, limits);
        ImPlot::SetNextMarkerStyle(marker_for(edge, ImPlotMarker_Diamond), ui::scaled(9.0f), color, ui::scaled(1.5f), pin.serie->color());
        ImPlot::PlotScatter("##pin", &pin.point.x, &y, 1, ImPlotItemFlags_NoFit);
    }

    Serie const* Plot::draw_hover_tooltip(Pin const& pin, Point& hovered, bool& on_curve)
    {
        constexpr float SNAP_RADIUS_PX = 10.0f;
        float const snap_radius = ui::scaled(SNAP_RADIUS_PX);
        ImVec2 mouse_px = ImGui::GetMousePos();
        ImPlotRect limits = ImPlot::GetPlotLimits();

        Serie const* closest_serie = nullptr;
        Point closest_point{0, 0};
        float best_distance = std::numeric_limits<float>::max();

        for (std::size_t i = 0; i < series_.size(); ++i)
        {
            if (not serie_bounds_[i].visible)
            {
                continue;
            }

            Serie::Nearby nearby;
            if (not series_[i]->find_near(mouse_px, snap_radius, nearby))
            {
                continue;
            }
            Point const& candidate = nearby.highest;

            double candidate_y = display_y(*series_[i], candidate);
            if (std::isnan(candidate_y))
            {
                continue;
            }
            // Offscreen samples enter the hover test at the visible edge.
            clamp_to_view(candidate_y, limits);
            ImVec2 candidate_px = ImPlot::PlotToPixels(candidate.x, candidate_y);

            double lowest_y = display_y(*series_[i], nearby.lowest);
            if (nearby.within and not std::isnan(lowest_y))
            {
                clamp_to_view(lowest_y, limits);
                float lowest_px = ImPlot::PlotToPixels(nearby.lowest.x, lowest_y).y;
                float top = std::min(candidate_px.y, lowest_px) - snap_radius;
                float bottom = std::max(candidate_px.y, lowest_px) + snap_radius;
                if (mouse_px.y >= top and mouse_px.y <= bottom)
                {
                    on_curve = true;
                }
            }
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

        if (closest_serie == nullptr)
        {
            return nullptr;
        }
        hovered = closest_point;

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

        double marker_y = display_y(*closest_serie, closest_point);
        Edge edge = clamp_to_view(marker_y, limits);

        ImGui::BeginTooltip();
        ImGui::Text("Serie: %s", closest_serie->label().c_str());
        ImGui::Separator();
        ImGui::Text("x: %s", x_buf);
        if (edge == Edge::ABOVE)
        {
            ImGui::Text("y: %s (above the view)", y_buf);
        }
        else if (edge == Edge::BELOW)
        {
            ImGui::Text("y: %s (below the view)", y_buf);
        }
        else
        {
            ImGui::Text("y: %s", y_buf);
        }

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

        bool on_pin = pin.active and pin.serie == closest_serie and pin.point.x == closest_point.x;
        if (pin.active and pin.serie != nullptr and not on_pin)
        {
            char dt_buf[48];
            signed_duration(dt_buf, sizeof(dt_buf), closest_point.x - pin.point.x);
            char dy_buf[48];
            signed_duration(dy_buf, sizeof(dy_buf), (closest_point.y - pin.point.y) * 1e-3);
            ImGui::Separator();
            ImGui::Text("From pin: %s", dt_buf);
            ImGui::Text("y - pin y: %s", dy_buf);
            ImGui::TextDisabled("Pin: %s", pin.serie->label().c_str());
        }
        ImGui::TextDisabled("Click to focus, Shift+click to pin, Shift+click empty space to unpin");
        ImGui::EndTooltip();

        ImVec4 no_fill = ImVec4(0, 0, 0, 0);
        ImPlot::SetNextMarkerStyle(marker_for(edge, ImPlotMarker_Cross), ui::scaled(12.0f), no_fill, ui::scaled(2.0f), closest_serie->color());
        ImPlot::PlotScatter("##closest", &closest_point.x, &marker_y, 1, ImPlotItemFlags_NoFit);
        return closest_serie;
    }
}

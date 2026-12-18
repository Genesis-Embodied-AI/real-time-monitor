#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <implot.h>

#include "serie.h"

using namespace std::chrono;

namespace rtm
{
    ImVec4 generate_random_color()
    {
        // procedural color generator: the gold ratio
        static double next_color_hue = 1.0 / (rand() % 99 + 1);
        constexpr double golden_ratio_conjugate = 0.618033988749895; // 1 / phi
        next_color_hue += golden_ratio_conjugate;
        next_color_hue = std::fmod(next_color_hue, 1.0);

        ImVec4 next_color{0, 0, 0, 1};
        ImGui::ColorConvertHSVtoRGB(static_cast<float>(next_color_hue), 0.5f, 0.99f,
                                    next_color.x, next_color.y, next_color.z);
        return next_color;
    }


    Serie::Serie(std::string const& name, std::vector<Point>&& raw_serie, ImVec4 color)
        : Serie(name, std::vector<std::vector<Point>>{std::move(raw_serie)}, color)
    {
    }

    Serie::Serie(std::string const& name, std::vector<std::vector<Point>>&& segments, ImVec4 color)
        : color_{color}
        , name_{name}
    {
        static std::atomic<uint64_t> next_uid{0};
        uid_ = next_uid.fetch_add(1, std::memory_order_relaxed);

        nanoseconds t1 = since_epoch();

        auto cmp = [](Point const& a, Point const& b) { return a.x < b.x; };
        std::size_t size = 0;
        for (auto& points : segments)
        {
            if (points.empty())
            {
                continue;
            }
            if (not std::is_sorted(points.begin(), points.end(), cmp))
            {
                std::stable_sort(points.begin(), points.end(), cmp);
            }
            size += points.size();
            Segment segment;
            segment.data = MinMaxPyramid{std::move(points)};
            segments_.push_back(std::move(segment));
        }
        std::sort(segments_.begin(), segments_.end(), [](Segment const& a, Segment const& b)
        {
            return a.data.points().front().x < b.data.points().front().x;
        });
        update_plot_id();

        nanoseconds t2 = since_epoch();
        printf("indexed in %f ms (%zu)\n", duration_cast<milliseconds_f>(t2 - t1).count(), size);
    }

    std::string const& Serie::name() const
    {
        if (display_name_.empty())
        {
            return name_;
        }
        return display_name_;
    }

    void Serie::set_display_name(std::string const& n)
    {
        display_name_ = n;
        update_plot_id();
    }

    std::string Serie::label() const
    {
        std::string text = name();
        if (segments_.size() > 1)
        {
            text += " [";
            text += std::to_string(segments_.size());
            text += " snippets]";
        }
        return text;
    }

    void Serie::update_plot_id()
    {
        plot_id_ = label();
        plot_id_ += "###";
        plot_id_ += name_;
        plot_id_ += '#';
        plot_id_ += std::to_string(uid_);
    }

    std::string const& Serie::plot_id() const
    {
        return plot_id_;
    }

    double Serie::last_x() const
    {
        double x = std::numeric_limits<double>::lowest();
        for (auto const& segment : segments_)
        {
            x = std::max(x, segment.data.points().back().x);
        }
        return x;
    }

    bool Serie::plot(bool visible, bool envelope)
    {
        ImPlot::SetNextLineStyle(color_);
        for (auto& segment : segments_)
        {
            segment.envelope_drawn = false;
            segment.drawn = nullptr;
            segment.drawn_count = 0;
        }

        bool drawn = false;
        bool downsampled = false;
        if (visible)
        {
            ImPlotRect limits = ImPlot::GetPlotLimits();
            std::size_t columns = static_cast<std::size_t>(std::max(1.0f, ImPlot::GetPlotSize().x));

            for (auto& segment : segments_)
            {
                auto const& points = segment.data.points();
                if (points.back().x < limits.X.Min or points.front().x > limits.X.Max)
                {
                    continue;
                }
                if (drawn)
                {
                    ImPlot::SetNextLineStyle(color_);
                }
                if (plot_segment(segment, limits, columns, envelope))
                {
                    downsampled = true;
                }
                drawn = true;
            }
        }

        if (not drawn)
        {
            // Still submit the item so the legend entry exists and the HideNextItem() is consumed.
            ImPlot::PlotLine(plot_id_.c_str(), static_cast<double const*>(nullptr), static_cast<double const*>(nullptr), 0);
        }
        return downsampled;
    }

    bool Serie::plot_segment(Segment& segment, ImPlotRect const& limits, std::size_t columns, bool envelope)
    {
        auto const& points = segment.data.points();

        std::size_t first;
        std::size_t last;
        segment.data.visible_range(limits.X.Min, limits.X.Max, first, last);
        std::size_t count = last - first;

        if (count <= columns * 4)
        {
            ImPlot::PlotLine(plot_id_.c_str(), &points[first].x, &points[first].y,
                static_cast<int>(count), 0, 0, sizeof(Point));
            segment.drawn = &points[first];
            segment.drawn_count = count;
            return false;
        }

        if (envelope)
        {
            if (segment.envelope_x_min != limits.X.Min or segment.envelope_x_max != limits.X.Max or segment.envelope_columns != columns)
            {
                segment.data.envelope(limits.X.Min, limits.X.Max, columns, segment.envelope);
                segment.envelope_x_min = limits.X.Min;
                segment.envelope_x_max = limits.X.Max;
                segment.envelope_columns = columns;
            }
            constexpr float BAND_ALPHA = 0.3f;
            constexpr int STRIDE = sizeof(MinMaxPyramid::Column);
            MinMaxPyramid::Column const* columns_data = segment.envelope.data();
            ImPlot::SetNextFillStyle(color_, BAND_ALPHA);
            ImPlot::PlotShaded(plot_id_.c_str(), &columns_data->x, &columns_data->min, &columns_data->max,
                static_cast<int>(segment.envelope.size()), 0, 0, STRIDE);
            constexpr float EDGE_ALPHA = 0.5f;
            ImVec4 edge = color_;
            edge.w = EDGE_ALPHA;
            ImPlot::SetNextLineStyle(edge, 1.0f);
            ImPlot::PlotLine(plot_id_.c_str(), &columns_data->x, &columns_data->max,
                static_cast<int>(segment.envelope.size()), 0, 0, STRIDE);
            ImPlot::SetNextLineStyle(color_);
            ImPlot::PlotLine(plot_id_.c_str(), &columns_data->x, &columns_data->mean,
                static_cast<int>(segment.envelope.size()), 0, 0, STRIDE);
            segment.envelope_drawn = true;
            return true;
        }

        if (segment.reduced_x_min != limits.X.Min or segment.reduced_x_max != limits.X.Max or segment.reduced_columns != columns)
        {
            segment.data.downsample(limits.X.Min, limits.X.Max, columns, segment.reduced);
            segment.reduced_x_min = limits.X.Min;
            segment.reduced_x_max = limits.X.Max;
            segment.reduced_columns = columns;
        }

        ImPlot::PlotLine(plot_id_.c_str(), &segment.reduced.data()->x, &segment.reduced.data()->y,
            static_cast<int>(segment.reduced.size()), 0, 0, sizeof(Point));
        segment.drawn = segment.reduced.data();
        segment.drawn_count = segment.reduced.size();
        return true;
    }

    double Serie::period_at(double x) const
    {
        auto it = std::upper_bound(periods_.begin(), periods_.end(), x,
            [](double v, Point const& p) { return v < p.x; });
        if (it == periods_.begin())
        {
            return 0;
        }
        return std::prev(it)->y;
    }

    namespace
    {
        constexpr float DASH_PX = 6.0f;
        constexpr float DASH_PERIOD_PX = 10.0f;

        // Dashes are anchored on absolute pixel positions so they do not crawl while panning.
        void draw_dashed_horizontal(ImDrawList* draw_list, float x0, float x1, float y, ImU32 color)
        {
            for (float x = std::floor(x0 / DASH_PERIOD_PX) * DASH_PERIOD_PX; x < x1; x += DASH_PERIOD_PX)
            {
                float a = std::max(x, x0);
                float b = std::min(x + DASH_PX, x1);
                if (a < b)
                {
                    draw_list->AddLine(ImVec2(a, y), ImVec2(b, y), color, 1.5f);
                }
            }
        }

        void draw_dashed_vertical(ImDrawList* draw_list, float x, float y0, float y1, ImU32 color)
        {
            if (y1 < y0)
            {
                std::swap(y0, y1);
            }
            for (float y = std::floor(y0 / DASH_PERIOD_PX) * DASH_PERIOD_PX; y < y1; y += DASH_PERIOD_PX)
            {
                float a = std::max(y, y0);
                float b = std::min(y + DASH_PX, y1);
                if (a < b)
                {
                    draw_list->AddLine(ImVec2(x, a), ImVec2(x, b), color, 1.5f);
                }
            }
        }
    }

    void Serie::plot_misses(double factor)
    {
        if (periods_.empty())
        {
            return;
        }

        ImU32 const red = ImGui::GetColorU32(ImVec4(1.0f, 0.38f, 0.38f, 0.9f));
        constexpr float TICK_WEIGHT = 1.5f;
        constexpr float TICK_HEIGHT = 6.0f;
        constexpr float TRIANGLE_HALF = 3.5f;
        constexpr float TRIANGLE_HEIGHT = 6.0f;
        constexpr float TRIANGLE_GAP = 2.0f;
        ImDrawList* draw_list = ImPlot::GetPlotDrawList();
        float tick_top = ImPlot::GetPlotPos().y;

        auto mark = [&](double x, double peak)
        {
            ImVec2 top = ImPlot::PlotToPixels(x, peak);
            float tip_y = top.y - TRIANGLE_GAP;
            draw_list->AddTriangleFilled(ImVec2(top.x - TRIANGLE_HALF, tip_y - TRIANGLE_HEIGHT),
                                         ImVec2(top.x + TRIANGLE_HALF, tip_y - TRIANGLE_HEIGHT),
                                         ImVec2(top.x, tip_y), red);
            draw_list->AddLine(ImVec2(top.x, tick_top), ImVec2(top.x, tick_top + TICK_HEIGHT), red, TICK_WEIGHT);
        };

        ImPlot::PushPlotClipRect();
        for (auto const& segment : segments_)
        {
            if (segment.envelope_drawn)
            {
                for (auto const& column : segment.envelope)
                {
                    double period = period_at(column.max_x);
                    if (period > 0 and column.max > period * factor)
                    {
                        mark(column.x, column.max);
                    }
                }
                continue;
            }
            for (std::size_t i = 0; i < segment.drawn_count; ++i)
            {
                Point const& point = segment.drawn[i];
                double period = period_at(point.x);
                if (period > 0 and point.y > period * factor)
                {
                    mark(point.x, point.y);
                }
            }
        }
        ImPlot::PopPlotClipRect();
    }

    void Serie::plot_deadline(double factor) const
    {
        if (periods_.empty() or segments_.empty())
        {
            return;
        }

        ImPlotRect limits = ImPlot::GetPlotLimits();
        ImVec4 color = color_;
        color.w = 0.9f;
        ImU32 color_u32 = ImGui::GetColorU32(color);
        ImDrawList* draw_list = ImPlot::GetPlotDrawList();

        ImPlot::PushPlotClipRect();
        for (std::size_t i = 0; i < periods_.size(); ++i)
        {
            double x0 = periods_[i].x;
            double x1 = last_x();
            if (i + 1 < periods_.size())
            {
                x1 = periods_[i + 1].x;
            }
            double y = periods_[i].y * factor;
            if (y <= 0)
            {
                continue;
            }

            // Only where the curve has data: nothing is drawn between fused snippets.
            for (auto const& segment : segments_)
            {
                double begin = segment.data.points().front().x;
                double end = segment.data.points().back().x;

                bool step_inside = x0 >= begin and x0 <= end;
                if (i > 0 and periods_[i - 1].y > 0 and step_inside and x0 >= limits.X.Min and x0 <= limits.X.Max)
                {
                    ImVec2 from = ImPlot::PlotToPixels(x0, periods_[i - 1].y * factor);
                    ImVec2 to   = ImPlot::PlotToPixels(x0, y);
                    draw_dashed_vertical(draw_list, from.x, from.y, to.y, color_u32);
                }

                double a = std::max({x0, begin, limits.X.Min});
                double b = std::min({x1, end, limits.X.Max});
                if (a < b)
                {
                    ImVec2 from = ImPlot::PlotToPixels(a, y);
                    ImVec2 to   = ImPlot::PlotToPixels(b, y);
                    draw_dashed_horizontal(draw_list, std::min(from.x, to.x), std::max(from.x, to.x), from.y, color_u32);
                }
            }
        }
        ImPlot::PopPlotClipRect();
    }

    bool Serie::find_highest_near(ImVec2 mouse_px, float radius_px, Point& out) const
    {
        if (segments_.empty())
        {
            return false;
        }

        double x_lo = ImPlot::PixelsToPlot(mouse_px.x - radius_px, mouse_px.y).x;
        double x_hi = ImPlot::PixelsToPlot(mouse_px.x + radius_px, mouse_px.y).x;
        if (x_hi < x_lo)
        {
            std::swap(x_lo, x_hi);
        }

        auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
        auto cmp_high = [](double x, Point const& p) { return x < p.x; };

        bool found = false;
        for (auto const& segment : segments_)
        {
            auto const& points = segment.data.points();
            auto begin = std::lower_bound(points.begin(), points.end(), x_lo, cmp_low);
            auto end   = std::upper_bound(begin, points.end(), x_hi, cmp_high);
            if (begin == end)
            {
                continue;
            }

            std::size_t min_index;
            std::size_t max_index;
            segment.data.extrema(static_cast<std::size_t>(begin - points.begin()),
                                 static_cast<std::size_t>(end - points.begin()),
                                 min_index, max_index);
            if (not found or points[max_index].y > out.y)
            {
                out = points[max_index];
                found = true;
            }
        }
        if (found)
        {
            return true;
        }

        double x = ImPlot::PixelsToPlot(mouse_px).x;
        double best_dx = std::numeric_limits<double>::max();
        for (auto const& segment : segments_)
        {
            auto const& points = segment.data.points();
            auto it = std::lower_bound(points.begin(), points.end(), x, cmp_low);
            if (it != points.end() and std::abs(it->x - x) < best_dx)
            {
                best_dx = std::abs(it->x - x);
                out = *it;
            }
            if (it != points.begin() and std::abs(std::prev(it)->x - x) < best_dx)
            {
                best_dx = std::abs(std::prev(it)->x - x);
                out = *std::prev(it);
            }
        }
        return true;
    }

    Statistics Serie::compute_statistics(double begin, double end, double deadline_factor) const
    {
        if (segments_.empty() or not (begin <= end))
        {
            return Statistics{};
        }

        auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
        auto cmp_high = [](double x, Point const& p) { return x < p.x; };
        auto cmp_period = [](double v, Point const& p) { return v < p.x; };

        Statistics stats;
        stats.min = std::numeric_limits<double>::max();
        stats.max = std::numeric_limits<double>::lowest();

        // Welford: E[x^2] - E[x]^2 goes negative (NaN stddev) on near-constant data.
        double count = 0;
        double mean = 0;
        double m2 = 0;
        double square_sum = 0;
        std::size_t late = 0;

        for (auto const& segment : segments_)
        {
            auto const& points = segment.data.points();
            auto first = std::lower_bound(points.begin(), points.end(), begin, cmp_low);
            auto last  = std::upper_bound(first, points.end(), end, cmp_high);
            if (first == last)
            {
                continue;
            }

            std::size_t min_index;
            std::size_t max_index;
            segment.data.extrema(static_cast<std::size_t>(first - points.begin()),
                                 static_cast<std::size_t>(last - points.begin()),
                                 min_index, max_index);
            stats.min = std::min(stats.min, points[min_index].y);
            stats.max = std::max(stats.max, points[max_index].y);

            auto period_it = std::upper_bound(periods_.begin(), periods_.end(), first->x, cmp_period);
            double period = 0;
            if (period_it != periods_.begin())
            {
                period = std::prev(period_it)->y;
            }

            for (auto it = first; it != last; ++it)
            {
                while (period_it != periods_.end() and period_it->x <= it->x)
                {
                    period = period_it->y;
                    ++period_it;
                }
                if (period > 0 and it->y > period * deadline_factor)
                {
                    ++late;
                }

                count += 1;
                double delta = it->y - mean;
                mean += delta / count;
                m2 += delta * (it->y - mean);
                square_sum += it->y * it->y;
            }
        }

        if (count == 0)
        {
            return Statistics{};
        }

        stats.valid = true;
        stats.average = mean;
        stats.rms = std::sqrt(square_sum / count);
        stats.standard_deviation = std::sqrt(m2 / count);
        stats.has_deadline = not periods_.empty() and deadline_factor > 0;
        stats.count = static_cast<std::size_t>(count);
        stats.late = late;
        return stats;
    }
}

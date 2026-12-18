#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <implot.h>

#include "serie.h"
#include "theme.h"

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

        auto cmp = [](Point const& a, Point const& b) { return a.x < b.x; };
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
            Segment segment;
            segment.data = MinMaxPyramid{std::move(points)};
            segments_.push_back(std::move(segment));
        }
        std::sort(segments_.begin(), segments_.end(), [](Segment const& a, Segment const& b)
        {
            return a.data.points().front().x < b.data.points().front().x;
        });
        update_plot_id();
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

    bool Serie::plot(bool visible, bool relative, bool envelope)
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
        if (relative and not has_periods())
        {
            visible = false;
        }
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
                if (plot_segment(segment, limits, columns, relative, envelope))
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

    void Serie::plot_points(Point const* points, std::size_t count, bool relative) const
    {
        if (not relative)
        {
            ImPlot::PlotLine(plot_id_.c_str(), &points->x, &points->y, static_cast<int>(count), 0, 0, sizeof(Point));
            return;
        }

        struct Source
        {
            Point const* points;
            Serie const* serie;
        };
        Source source{points, this};
        auto getter = [](int index, void* data)
        {
            Source const& src = *static_cast<Source const*>(data);
            Point const& point = src.points[index];
            double period = src.serie->period_at(point.x);
            double y = std::numeric_limits<double>::quiet_NaN();
            if (period > 0)
            {
                y = point.y / period;
            }
            return ImPlotPoint(point.x, y);
        };
        ImPlot::PlotLineG(plot_id_.c_str(), getter, &source, static_cast<int>(count));
    }

    bool Serie::plot_segment(Segment& segment, ImPlotRect const& limits, std::size_t columns, bool relative, bool envelope)
    {
        auto const& points = segment.data.points();

        std::size_t first;
        std::size_t last;
        segment.data.visible_range(limits.X.Min, limits.X.Max, first, last);
        std::size_t count = last - first;

        if (count <= columns * 4)
        {
            plot_points(&points[first], count, relative);
            segment.drawn = &points[first];
            segment.drawn_count = count;
            return false;
        }

        if (envelope)
        {
            plot_envelope(segment, limits, columns, relative);
            return true;
        }

        if (segment.reduced_x_min != limits.X.Min or segment.reduced_x_max != limits.X.Max
            or segment.reduced_columns != columns or segment.reduced_relative != relative)
        {
            if (relative)
            {
                downsample_relative(segment, limits, columns);
            }
            else
            {
                segment.data.downsample(limits.X.Min, limits.X.Max, columns, segment.reduced);
            }
            segment.reduced_x_min = limits.X.Min;
            segment.reduced_x_max = limits.X.Max;
            segment.reduced_columns = columns;
            segment.reduced_relative = relative;
        }

        plot_points(segment.reduced.data(), segment.reduced.size(), relative);
        segment.drawn = segment.reduced.data();
        segment.drawn_count = segment.reduced.size();
        return true;
    }

    void Serie::plot_envelope(Segment& segment, ImPlotRect const& limits, std::size_t columns, bool relative)
    {
        if (segment.envelope_x_min != limits.X.Min or segment.envelope_x_max != limits.X.Max
            or segment.envelope_columns != columns or segment.envelope_relative != relative)
        {
            if (relative)
            {
                envelope_relative(segment, limits, columns);
            }
            else
            {
                segment.data.envelope(limits.X.Min, limits.X.Max, columns, segment.envelope);
            }
            segment.envelope_x_min = limits.X.Min;
            segment.envelope_x_max = limits.X.Max;
            segment.envelope_columns = columns;
            segment.envelope_relative = relative;
        }

        constexpr float BAND_ALPHA = 0.3f;
        constexpr int STRIDE = sizeof(MinMaxPyramid::Column);
        MinMaxPyramid::Column const* data = segment.envelope.data();
        int count = static_cast<int>(segment.envelope.size());
        ImPlot::SetNextFillStyle(color_, BAND_ALPHA);
        ImPlot::PlotShaded(plot_id_.c_str(), &data->x, &data->min, &data->max, count, 0, 0, STRIDE);
        constexpr float EDGE_ALPHA = 0.5f;
        ImVec4 edge = color_;
        edge.w = EDGE_ALPHA;
        ImPlot::SetNextLineStyle(edge, ui::scaled(1.0f));
        ImPlot::PlotLine(plot_id_.c_str(), &data->x, &data->max, count, 0, 0, STRIDE);
        ImPlot::SetNextLineStyle(color_);
        ImPlot::PlotLine(plot_id_.c_str(), &data->x, &data->mean, count, 0, 0, STRIDE);
        segment.envelope_drawn = true;
    }

    void Serie::envelope_relative(Segment& segment, ImPlotRect const& limits, std::size_t columns) const
    {
        // Columns never span a period change, so each one is divided by a single period.
        std::vector<double> bounds{limits.X.Min};
        for (auto const& step : periods_)
        {
            if (step.x > limits.X.Min and step.x < limits.X.Max)
            {
                bounds.push_back(step.x);
            }
        }
        bounds.push_back(limits.X.Max);

        segment.envelope.clear();
        std::vector<MinMaxPyramid::Column> part;
        double width = limits.X.Max - limits.X.Min;
        for (std::size_t i = 0; i + 1 < bounds.size(); ++i)
        {
            double from = bounds[i];
            double to = bounds[i + 1];
            std::size_t part_columns = std::max<std::size_t>(1,
                static_cast<std::size_t>(static_cast<double>(columns) * (to - from) / width));
            segment.data.envelope(from, to, part_columns, part);
            bool first_part = i == 0;
            bool last_part = i + 2 == bounds.size();
            for (MinMaxPyramid::Column column : part)
            {
                if ((column.x < from and not first_part) or (column.x > to and not last_part))
                {
                    continue;
                }
                if (not segment.envelope.empty() and column.x < segment.envelope.back().x)
                {
                    continue;
                }
                double period = period_at(column.x);
                if (period <= 0)
                {
                    continue;
                }
                column.min /= period;
                column.max /= period;
                column.mean /= period;
                segment.envelope.push_back(column);
            }
        }
    }

    void Serie::plot_misses(double factor, bool relative)
    {
        if (not has_periods())
        {
            return;
        }

        ImU32 const red = ImGui::GetColorU32(ImVec4(1.0f, 0.38f, 0.38f, 0.9f));
        float const weight = ui::scaled(1.5f);
        float const rug_height = ui::scaled(6.0f);
        ImDrawList* draw_list = ImPlot::GetPlotDrawList();
        float rug_top = ImPlot::GetPlotPos().y;

        // Envelope columns are already divided by their period in relative units; samples are not.
        auto displayed = [&](Point const& p)
        {
            if (not relative)
            {
                return p.y;
            }
            double period = period_at(p.x);
            if (period <= 0)
            {
                return std::numeric_limits<double>::quiet_NaN();
            }
            return p.y / period;
        };
        // A small triangle points down at the peak of a late spike; its time is also ticked along the top.
        float const triangle_half = ui::scaled(3.5f);
        float const triangle_height = ui::scaled(6.0f);
        float const triangle_gap = ui::scaled(2.0f);
        auto mark = [&](double x, double peak)
        {
            ImVec2 top = ImPlot::PlotToPixels(x, peak);
            float tip_y = top.y - triangle_gap;
            draw_list->AddTriangleFilled(ImVec2(top.x - triangle_half, tip_y - triangle_height),
                                         ImVec2(top.x + triangle_half, tip_y - triangle_height),
                                         ImVec2(top.x, tip_y), red);
            draw_list->AddLine(ImVec2(top.x, rug_top), ImVec2(top.x, rug_top + rug_height), red, weight);
        };

        ImPlot::PushPlotClipRect();
        for (auto const& segment : segments_)
        {
            if (segment.envelope_drawn)
            {
                for (auto const& column : segment.envelope)
                {
                    double period = period_at(column.max_x);
                    double limit = factor;
                    if (not relative)
                    {
                        limit = period * factor;
                    }
                    if (period <= 0 or column.max <= limit)
                    {
                        continue;
                    }
                    mark(column.x, column.max);
                }
                continue;
            }

            Point const* points = segment.drawn;
            for (std::size_t i = 0; i < segment.drawn_count; ++i)
            {
                double period = period_at(points[i].x);
                if (period <= 0 or points[i].y <= period * factor)
                {
                    continue;
                }
                mark(points[i].x, displayed(points[i]));
            }
        }
        ImPlot::PopPlotClipRect();
    }

    void Serie::downsample_relative(Segment& segment, ImPlotRect const& limits, std::size_t columns) const
    {
        // Across a period change, the raw maximum can miss the largest ratio.
        std::vector<double> bounds{limits.X.Min};
        for (auto const& step : periods_)
        {
            if (step.x > limits.X.Min and step.x < limits.X.Max)
            {
                bounds.push_back(step.x);
            }
        }
        bounds.push_back(limits.X.Max);
        if (bounds.size() == 2)
        {
            segment.data.downsample(limits.X.Min, limits.X.Max, columns, segment.reduced);
            return;
        }

        segment.reduced.clear();
        std::vector<Point> part;
        double width = limits.X.Max - limits.X.Min;
        for (std::size_t i = 0; i + 1 < bounds.size(); ++i)
        {
            double from = bounds[i];
            double to = bounds[i + 1];
            std::size_t part_columns = std::max<std::size_t>(1,
                static_cast<std::size_t>(static_cast<double>(columns) * (to - from) / width));
            segment.data.downsample(from, to, part_columns, part);
            bool first_part = i == 0;
            bool last_part = i + 2 == bounds.size();
            for (Point const& point : part)
            {
                if ((point.x < from and not first_part) or (point.x > to and not last_part))
                {
                    continue;
                }
                if (not segment.reduced.empty() and point.x < segment.reduced.back().x)
                {
                    continue;
                }
                segment.reduced.push_back(point);
            }
        }
    }

    bool Serie::has_periods() const
    {
        for (auto const& period : periods_)
        {
            if (period.y > 0)
            {
                return true;
            }
        }
        return false;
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

    void Serie::plot_deadline(double factor, bool relative) const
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
            double previous_y = 0;
            if (i > 0)
            {
                previous_y = periods_[i - 1].y * factor;
            }
            if (relative)
            {
                y = factor;
                previous_y = factor;
            }

            // Only where the curve has data: nothing is drawn between fused snippets.
            for (auto const& segment : segments_)
            {
                double begin = segment.data.points().front().x;
                double end = segment.data.points().back().x;

                bool step_inside = x0 >= begin and x0 <= end;
                if (i > 0 and periods_[i - 1].y > 0 and previous_y != y and step_inside
                    and x0 >= limits.X.Min and x0 <= limits.X.Max)
                {
                    ImVec2 from = ImPlot::PlotToPixels(x0, previous_y);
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

    bool Serie::find_near(ImVec2 mouse_px, float radius_px, Nearby& out) const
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
            if (not found or points[max_index].y > out.highest.y)
            {
                out.highest = points[max_index];
            }
            if (not found or points[min_index].y < out.lowest.y)
            {
                out.lowest = points[min_index];
            }
            found = true;
        }
        out.within = found;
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
                out.highest = *it;
            }
            if (it != points.begin() and std::abs(std::prev(it)->x - x) < best_dx)
            {
                best_dx = std::abs(std::prev(it)->x - x);
                out.highest = *std::prev(it);
            }
        }
        out.lowest = out.highest;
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
        bool declared = false;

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
                if (period > 0)
                {
                    declared = true;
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
        stats.has_deadline = declared and deadline_factor > 0;
        stats.count = static_cast<std::size_t>(count);
        stats.late = late;
        return stats;
    }
}

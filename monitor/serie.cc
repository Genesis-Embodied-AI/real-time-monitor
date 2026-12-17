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
        : color_{color}
        , name_{name}
    {
        static std::atomic<uint64_t> next_uid{0};
        uid_ = next_uid.fetch_add(1, std::memory_order_relaxed);
        update_plot_id();

        nanoseconds t1 = since_epoch();

        auto cmp = [](Point const& a, Point const& b) { return a.x < b.x; };
        if (not std::is_sorted(raw_serie.begin(), raw_serie.end(), cmp))
        {
            std::stable_sort(raw_serie.begin(), raw_serie.end(), cmp);
        }

        std::size_t size = raw_serie.size();
        data_ = MinMaxPyramid{std::move(raw_serie)};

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

    void Serie::update_plot_id()
    {
        plot_id_ = name();
        plot_id_ += "###";
        plot_id_ += name_;
        plot_id_ += '#';
        plot_id_ += std::to_string(uid_);
    }

    std::string const& Serie::plot_id() const
    {
        return plot_id_;
    }

    bool Serie::plot(bool visible, bool envelope)
    {
        auto const& points = data_.points();
        envelope_drawn_ = false;
        drawn_ = nullptr;
        drawn_count_ = 0;

        ImPlot::SetNextLineStyle(color_);

        if (points.empty() or not visible)
        {
            // Still submit the item so the legend entry exists and the HideNextItem() is consumed.
            ImPlot::PlotLine(plot_id_.c_str(), static_cast<double const*>(nullptr), static_cast<double const*>(nullptr), 0);
            return false;
        }

        ImPlotRect limits = ImPlot::GetPlotLimits();
        std::size_t columns = static_cast<std::size_t>(std::max(1.0f, ImPlot::GetPlotSize().x));

        std::size_t first;
        std::size_t last;
        data_.visible_range(limits.X.Min, limits.X.Max, first, last);
        std::size_t count = last - first;

        if (count <= columns * 4)
        {
            ImPlot::PlotLine(plot_id_.c_str(), &points[first].x, &points[first].y,
                static_cast<int>(count), 0, 0, sizeof(Point));
            drawn_ = &points[first];
            drawn_count_ = count;
            return false;
        }

        envelope_drawn_ = envelope;
        if (envelope)
        {
            if (envelope_x_min_ != limits.X.Min or envelope_x_max_ != limits.X.Max or envelope_columns_ != columns)
            {
                data_.envelope(limits.X.Min, limits.X.Max, columns, envelope_);
                envelope_x_min_ = limits.X.Min;
                envelope_x_max_ = limits.X.Max;
                envelope_columns_ = columns;
            }
            constexpr float BAND_ALPHA = 0.3f;
            constexpr int STRIDE = sizeof(MinMaxPyramid::Column);
            MinMaxPyramid::Column const* columns_data = envelope_.data();
            ImPlot::SetNextFillStyle(color_, BAND_ALPHA);
            ImPlot::PlotShaded(plot_id_.c_str(), &columns_data->x, &columns_data->min, &columns_data->max,
                static_cast<int>(envelope_.size()), 0, 0, STRIDE);
            constexpr float EDGE_ALPHA = 0.5f;
            ImVec4 edge = color_;
            edge.w = EDGE_ALPHA;
            ImPlot::SetNextLineStyle(edge, 1.0f);
            ImPlot::PlotLine(plot_id_.c_str(), &columns_data->x, &columns_data->max,
                static_cast<int>(envelope_.size()), 0, 0, STRIDE);
            ImPlot::SetNextLineStyle(color_);
            ImPlot::PlotLine(plot_id_.c_str(), &columns_data->x, &columns_data->mean,
                static_cast<int>(envelope_.size()), 0, 0, STRIDE);
            return true;
        }

        if (reduced_x_min_ != limits.X.Min or reduced_x_max_ != limits.X.Max or reduced_columns_ != columns)
        {
            data_.downsample(limits.X.Min, limits.X.Max, columns, reduced_);
            reduced_x_min_ = limits.X.Min;
            reduced_x_max_ = limits.X.Max;
            reduced_columns_ = columns;
        }

        ImPlot::PlotLine(plot_id_.c_str(), &reduced_.data()->x, &reduced_.data()->y,
            static_cast<int>(reduced_.size()), 0, 0, sizeof(Point));
        drawn_ = reduced_.data();
        drawn_count_ = reduced_.size();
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
        if (envelope_drawn_)
        {
            for (auto const& column : envelope_)
            {
                double period = period_at(column.max_x);
                if (period > 0 and column.max > period * factor)
                {
                    mark(column.x, column.max);
                }
            }
        }
        else
        {
            for (std::size_t i = 0; i < drawn_count_; ++i)
            {
                double period = period_at(drawn_[i].x);
                if (period > 0 and drawn_[i].y > period * factor)
                {
                    mark(drawn_[i].x, drawn_[i].y);
                }
            }
        }
        ImPlot::PopPlotClipRect();
    }

    void Serie::plot_deadline(double factor) const
    {
        auto const& points = data_.points();
        if (periods_.empty() or points.empty())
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
            double x1 = points.back().x;
            if (i + 1 < periods_.size())
            {
                x1 = periods_[i + 1].x;
            }
            double y = periods_[i].y * factor;
            if (y <= 0)
            {
                continue;
            }

            if (i > 0 and periods_[i - 1].y > 0 and x0 >= limits.X.Min and x0 <= limits.X.Max)
            {
                ImVec2 from = ImPlot::PlotToPixels(x0, periods_[i - 1].y * factor);
                ImVec2 to   = ImPlot::PlotToPixels(x0, y);
                draw_dashed_vertical(draw_list, from.x, from.y, to.y, color_u32);
            }

            double a = std::max(x0, limits.X.Min);
            double b = std::min(x1, limits.X.Max);
            if (a < b)
            {
                ImVec2 from = ImPlot::PlotToPixels(a, y);
                ImVec2 to   = ImPlot::PlotToPixels(b, y);
                draw_dashed_horizontal(draw_list, std::min(from.x, to.x), std::max(from.x, to.x), from.y, color_u32);
            }
        }
        ImPlot::PopPlotClipRect();
    }

    bool Serie::find_highest_near(ImVec2 mouse_px, float radius_px, Point& out) const
    {
        auto const& points = data_.points();
        if (points.empty())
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
        auto begin = std::lower_bound(points.begin(), points.end(), x_lo, cmp_low);
        auto end   = std::upper_bound(begin, points.end(), x_hi, cmp_high);

        if (begin != end)
        {
            std::size_t min_index;
            std::size_t max_index;
            data_.extrema(static_cast<std::size_t>(begin - points.begin()),
                          static_cast<std::size_t>(end - points.begin()),
                          min_index, max_index);
            out = points[max_index];
            return true;
        }

        double x = ImPlot::PixelsToPlot(mouse_px).x;
        auto it = std::lower_bound(points.begin(), points.end(), x, cmp_low);
        if (it == points.end())
        {
            out = points.back();
            return true;
        }
        if (it != points.begin() and (x - std::prev(it)->x) < (it->x - x))
        {
            --it;
        }
        out = *it;
        return true;
    }

    Statistics Serie::compute_statistics(double begin, double end, double deadline_factor) const
    {
        auto const& points = data_.points();
        if (points.empty() or not (begin <= end))
        {
            return Statistics{};
        }

        auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
        auto cmp_high = [](double x, Point const& p) { return x < p.x; };
        auto first = std::lower_bound(points.begin(), points.end(), begin, cmp_low);
        auto last  = std::upper_bound(first, points.end(), end, cmp_high);
        if (first == last)
        {
            return Statistics{};
        }

        std::size_t min_index;
        std::size_t max_index;
        data_.extrema(static_cast<std::size_t>(first - points.begin()),
                      static_cast<std::size_t>(last - points.begin()),
                      min_index, max_index);

        // Welford: E[x^2] - E[x]^2 goes negative (NaN stddev) on near-constant data.
        double count = 0;
        double mean = 0;
        double m2 = 0;
        double square_sum = 0;

        auto period_it = std::upper_bound(periods_.begin(), periods_.end(), first->x,
            [](double v, Point const& p) { return v < p.x; });
        double period = 0;
        if (period_it != periods_.begin())
        {
            period = std::prev(period_it)->y;
        }
        std::size_t late = 0;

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

        Statistics stats;
        stats.valid = true;
        stats.min = points[min_index].y;
        stats.max = points[max_index].y;
        stats.average = mean;
        stats.rms = std::sqrt(square_sum / count);
        stats.standard_deviation = std::sqrt(m2 / count);
        stats.has_deadline = not periods_.empty() and deadline_factor > 0;
        stats.count = static_cast<std::size_t>(count);
        stats.late = late;
        return stats;
    }
}

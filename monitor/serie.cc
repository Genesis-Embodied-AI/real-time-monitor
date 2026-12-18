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
            return false;
        }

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
        return true;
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

    Statistics Serie::compute_statistics(double begin, double end) const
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

        for (auto it = first; it != last; ++it)
        {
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
        return stats;
    }
}

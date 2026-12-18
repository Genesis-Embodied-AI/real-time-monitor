#include <algorithm>
#include <cmath>
#include <limits>

#include "distribution.h"

namespace rtm
{
    namespace
    {
        constexpr std::size_t BINS = 48;

        std::size_t rank(double quantile, std::size_t count)
        {
            double position = std::ceil(quantile * static_cast<double>(count));
            std::size_t index = static_cast<std::size_t>(std::max(1.0, position)) - 1;
            return std::min(index, count - 1);
        }
    }

    Distribution analyse(Serie const& serie, double begin, double end, double deadline_factor)
    {
        Distribution result;
        result.stats = serie.compute_statistics(begin, end, deadline_factor);
        if (not result.stats.valid)
        {
            return result;
        }

        std::vector<double> values;
        values.reserve(result.stats.count);
        double lowest_positive = std::numeric_limits<double>::max();
        bool has_worst = false;
        serie.for_each_segment([&](MinMaxPyramid const& data)
        {
            auto const& points = data.points();
            auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
            auto cmp_high = [](double x, Point const& p) { return x < p.x; };
            auto first = std::lower_bound(points.begin(), points.end(), begin, cmp_low);
            auto last  = std::upper_bound(first, points.end(), end, cmp_high);
            if (first == last)
            {
                return;
            }

            std::size_t min_index;
            std::size_t max_index;
            data.extrema(static_cast<std::size_t>(first - points.begin()),
                         static_cast<std::size_t>(last - points.begin()), min_index, max_index);
            if (not has_worst or points[max_index].y > result.worst.y)
            {
                result.worst = points[max_index];
                has_worst = true;
            }

            for (auto it = first; it != last; ++it)
            {
                values.push_back(it->y);
                if (it->y > 0 and it->y < lowest_positive)
                {
                    lowest_positive = it->y;
                }
            }
        });
        if (values.empty())
        {
            return result;
        }

        double highest = result.worst.y;
        for (double value : values)
        {
            if (value <= 0)
            {
                ++result.not_positive;
            }
        }
        if (highest > 0)
        {
            double low = lowest_positive;
            double high = highest;
            if (not (high > low))
            {
                constexpr double SINGLE_VALUE_SPREAD = 1.1;
                low = highest / SINGLE_VALUE_SPREAD;
                high = highest * SINGLE_VALUE_SPREAD;
            }
            double span = std::log(high / low);
            result.edges.resize(BINS + 1);
            result.counts.assign(BINS + 1, 0.0);
            for (std::size_t i = 0; i <= BINS; ++i)
            {
                double fraction = static_cast<double>(i) / static_cast<double>(BINS);
                result.edges[i] = low * std::exp(span * fraction);
            }
            for (double value : values)
            {
                if (value <= 0)
                {
                    continue;
                }
                double position = std::log(value / low) / span * static_cast<double>(BINS);
                position = std::clamp(position, 0.0, static_cast<double>(BINS - 1));
                result.counts[static_cast<std::size_t>(position)] += 1.0;
            }
            result.counts[BINS] = result.counts[BINS - 1];
        }

        // Ranks must be in ascending order.
        std::size_t count = values.size();
        std::size_t ranks[] = {rank(0.5, count), rank(0.99, count), rank(0.999, count), rank(0.9999, count)};
        double* outputs[] = {&result.p50, &result.p99, &result.p999, &result.p9999};
        auto from = values.begin();
        for (std::size_t i = 0; i < 4; ++i)
        {
            auto nth = values.begin() + static_cast<std::ptrdiff_t>(ranks[i]);
            if (nth >= from)
            {
                std::nth_element(from, nth, values.end());
                from = nth;
            }
            *outputs[i] = *nth;
        }
        return result;
    }
}

#include <algorithm>
#include <cmath>

#include "envelope.h"

namespace rtm
{
    std::vector<EnvelopeColumn> max_envelope(Serie const& serie, double x_min, double x_max, std::size_t columns)
    {
        std::vector<EnvelopeColumn> result(columns);
        if (columns == 0 or not (x_max > x_min))
        {
            return result;
        }
        double column_width = (x_max - x_min) / static_cast<double>(columns);
        auto column_of = [&](double x)
        {
            double position = std::floor((x - x_min) / column_width);
            position = std::clamp(position, 0.0, static_cast<double>(columns - 1));
            return static_cast<std::size_t>(position);
        };
        auto cmp_low = [](Point const& p, double x) { return p.x < x; };
        auto cmp_high = [](double x, Point const& p) { return x < p.x; };

        serie.for_each_segment([&](MinMaxPyramid const& data)
        {
            auto const& points = data.points();
            auto begin = std::lower_bound(points.begin(), points.end(), x_min, cmp_low);
            auto end = std::upper_bound(begin, points.end(), x_max, cmp_high);
            if (begin == end)
            {
                return;
            }

            auto from = begin;
            std::size_t last_column = column_of(std::prev(end)->x);
            for (std::size_t c = column_of(begin->x); c <= last_column; ++c)
            {
                auto to = end;
                if (c < last_column)
                {
                    double x_end = x_min + column_width * static_cast<double>(c + 1);
                    to = std::lower_bound(from, end, x_end, cmp_low);
                }
                if (from < to)
                {
                    std::size_t min_index;
                    std::size_t max_index;
                    data.extrema(static_cast<std::size_t>(from - points.begin()),
                                 static_cast<std::size_t>(to - points.begin()), min_index, max_index);
                    Point const& worst = points[max_index];
                    if (not result[c].valid or worst.y > result[c].worst.y)
                    {
                        result[c].valid = true;
                        result[c].worst = worst;
                    }
                }
                from = to;
            }
        });
        return result;
    }

    bool time_span(Serie const& serie, double& first, double& last)
    {
        bool any = false;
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
                last = points.back().x;
                any = true;
            }
            first = std::min(first, points.front().x);
            last = std::max(last, points.back().x);
        });
        return any;
    }
}

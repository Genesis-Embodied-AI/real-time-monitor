#include <algorithm>
#include <cmath>
#include <limits>
#include <system_error>

#include "data.h"

namespace rtm
{
    MinMaxPyramid::MinMaxPyramid(std::vector<Point>&& points)
        : points_{std::move(points)}
    {
        std::size_t const n = points_.size();
        if (n == 0)
        {
            return;
        }

        std::vector<Extrema> level;
        level.reserve(n / FANOUT + 1);
        for (std::size_t begin = 0; begin < n; begin += FANOUT)
        {
            std::size_t end = std::min(begin + FANOUT, n);
            Extrema block = point_extrema(begin);
            for (std::size_t i = begin + 1; i < end; ++i)
            {
                merge(block, point_extrema(i));
            }
            level.push_back(block);
        }
        levels_.push_back(std::move(level));

        while (levels_.back().size() > FANOUT)
        {
            std::vector<Extrema> const& below = levels_.back();
            std::vector<Extrema> next;
            next.reserve(below.size() / FANOUT + 1);
            for (std::size_t begin = 0; begin < below.size(); begin += FANOUT)
            {
                std::size_t end = std::min(begin + FANOUT, below.size());
                Extrema block = below[begin];
                for (std::size_t i = begin + 1; i < end; ++i)
                {
                    merge(block, below[i]);
                }
                next.push_back(block);
            }
            levels_.push_back(std::move(next));
        }
    }

    MinMaxPyramid::Extrema MinMaxPyramid::point_extrema(std::size_t index) const
    {
        double y = points_[index].y;
        return Extrema{y, y, index, index, y};
    }

    void MinMaxPyramid::merge(Extrema& result, Extrema const& other)
    {
        if (other.min_y < result.min_y)
        {
            result.min_y = other.min_y;
            result.min = other.min;
        }
        if (other.max_y > result.max_y)
        {
            result.max_y = other.max_y;
            result.max = other.max;
        }
        result.sum += other.sum;
    }

    void MinMaxPyramid::visible_range(double x_min, double x_max, std::size_t& first, std::size_t& last) const
    {
        auto cmp_low  = [](Point const& p, double x) { return p.x < x; };
        auto cmp_high = [](double x, Point const& p) { return x < p.x; };

        auto begin = std::lower_bound(points_.begin(), points_.end(), x_min, cmp_low);
        auto end   = std::upper_bound(begin, points_.end(), x_max, cmp_high);

        if (begin != points_.begin())
        {
            --begin;
        }
        if (end != points_.end())
        {
            ++end;
        }

        first = static_cast<std::size_t>(begin - points_.begin());
        last  = static_cast<std::size_t>(end   - points_.begin());
    }

    void MinMaxPyramid::extrema(std::size_t begin, std::size_t end, std::size_t& min_index, std::size_t& max_index) const
    {
        Extrema result = range(begin, end);
        min_index = result.min;
        max_index = result.max;
    }

    MinMaxPyramid::Extrema MinMaxPyramid::range(std::size_t begin, std::size_t end) const
    {
        Extrema result = point_extrema(begin);

        std::size_t lo = begin + 1;
        std::size_t hi = end;
        while (lo < hi and lo % FANOUT != 0)
        {
            merge(result, point_extrema(lo++));
        }
        while (hi > lo and hi % FANOUT != 0)
        {
            merge(result, point_extrema(--hi));
        }
        lo /= FANOUT;
        hi /= FANOUT;

        // Blocks [lo, hi) at a level are always complete: hi * FANOUT^(k+1) <= end <= size.
        for (std::size_t k = 0; lo < hi; ++k)
        {
            std::vector<Extrema> const& blocks = levels_[k];
            auto merge_block = [&](std::size_t b)
            {
                merge(result, blocks[b]);
            };

            if (k + 1 == levels_.size())
            {
                for (std::size_t b = lo; b < hi; ++b)
                {
                    merge_block(b);
                }
                break;
            }

            while (lo < hi and lo % FANOUT != 0)
            {
                merge_block(lo++);
            }
            while (hi > lo and hi % FANOUT != 0)
            {
                merge_block(--hi);
            }
            lo /= FANOUT;
            hi /= FANOUT;
        }

        return result;
    }

    template<typename Visit>
    void MinMaxPyramid::for_each_column(double x_min, double x_max, std::size_t columns,
                                        std::size_t& before, std::size_t& after, Visit&& visit) const
    {
        before = points_.size();
        after = points_.size();
        if (points_.empty() or columns == 0)
        {
            return;
        }

        std::size_t begin;
        std::size_t end;
        visible_range(x_min, x_max, begin, end);

        if (points_[begin].x < x_min)
        {
            before = begin;
            ++begin;
        }
        if (end > begin and points_[end - 1].x > x_max)
        {
            --end;
            after = end;
        }

        auto cmp_low = [](Point const& p, double x) { return p.x < x; };
        double const width = (x_max - x_min) / static_cast<double>(columns);

        std::size_t column_begin = begin;
        for (std::size_t c = 0; c < columns and column_begin < end; ++c)
        {
            std::size_t column_end = end;
            if (c + 1 < columns)
            {
                double boundary = x_min + width * static_cast<double>(c + 1);

                std::size_t low = column_begin;
                std::size_t high = column_begin;
                std::size_t step = 1;
                while (high < end and points_[high].x < boundary)
                {
                    low = high + 1;
                    high += step;
                    step *= 2;
                }
                high = std::min(high, end);
                auto it = std::lower_bound(points_.begin() + static_cast<std::ptrdiff_t>(low),
                                           points_.begin() + static_cast<std::ptrdiff_t>(high),
                                           boundary, cmp_low);
                column_end = static_cast<std::size_t>(it - points_.begin());
            }
            if (column_end == column_begin)
            {
                continue;
            }
            visit(column_begin, column_end);
            column_begin = column_end;
        }
    }

    void MinMaxPyramid::downsample(double x_min, double x_max, std::size_t columns, std::vector<Point>& out) const
    {
        out.clear();
        std::size_t before;
        std::size_t after;
        std::vector<Point> body;
        for_each_column(x_min, x_max, columns, before, after, [&](std::size_t begin, std::size_t end)
        {
            Extrema e = range(begin, end);
            std::size_t indices[4] = {begin, e.min, e.max, end - 1};
            std::sort(std::begin(indices), std::end(indices));
            std::size_t previous = std::numeric_limits<std::size_t>::max();
            for (std::size_t index : indices)
            {
                if (index != previous)
                {
                    body.push_back(points_[index]);
                    previous = index;
                }
            }
        });

        if (before < points_.size())
        {
            out.push_back(points_[before]);
        }
        out.insert(out.end(), body.begin(), body.end());
        if (after < points_.size())
        {
            out.push_back(points_[after]);
        }
    }

    void MinMaxPyramid::envelope(double x_min, double x_max, std::size_t columns, std::vector<Column>& out) const
    {
        out.clear();
        std::size_t before;
        std::size_t after;
        std::vector<Column> body;
        for_each_column(x_min, x_max, columns, before, after, [&](std::size_t begin, std::size_t end)
        {
            Extrema e = range(begin, end);
            double x = (points_[begin].x + points_[end - 1].x) * 0.5;
            body.push_back({x, e.min_y, e.max_y, e.sum / static_cast<double>(end - begin), points_[e.max].x});
        });

        auto single = [this](std::size_t index)
        {
            Point const& p = points_[index];
            return Column{p.x, p.y, p.y, p.y, p.x};
        };
        if (before < points_.size())
        {
            out.push_back(single(before));
        }
        out.insert(out.end(), body.begin(), body.end());
        if (after < points_.size())
        {
            out.push_back(single(after));
        }
    }
}

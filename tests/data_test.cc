#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

#include "test_helpers.h"
#include "rtm/data.h"

namespace
{
    std::vector<Point> make_serie(std::size_t n, uint32_t seed)
    {
        std::mt19937 rng{seed};
        std::normal_distribution<double> noise{1.0, 0.01};
        std::vector<Point> serie;
        serie.reserve(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            serie.push_back({static_cast<double>(i) * 0.001, noise(rng)});
        }
        return serie;
    }

    // Brute force reference: is every column extremum of the raw data in 'out'?
    bool keeps_column_extrema(std::vector<Point> const& raw, std::vector<Point> const& out,
                              double x_min, double x_max, std::size_t columns)
    {
        double width = (x_max - x_min) / static_cast<double>(columns);
        for (std::size_t c = 0; c < columns; ++c)
        {
            double lo = x_min + width * static_cast<double>(c);
            double hi = x_min + width * static_cast<double>(c + 1);
            bool last_column = (c + 1 == columns);

            auto in_column = [&](Point const& p)
            {
                if (last_column)
                {
                    return p.x >= lo and p.x <= x_max;
                }
                return p.x >= lo and p.x < hi;
            };

            double raw_min = std::numeric_limits<double>::max();
            double raw_max = std::numeric_limits<double>::lowest();
            for (auto const& p : raw)
            {
                if (in_column(p))
                {
                    raw_min = std::min(raw_min, p.y);
                    raw_max = std::max(raw_max, p.y);
                }
            }

            double out_min = std::numeric_limits<double>::max();
            double out_max = std::numeric_limits<double>::lowest();
            for (auto const& p : out)
            {
                if (in_column(p))
                {
                    out_min = std::min(out_min, p.y);
                    out_max = std::max(out_max, p.y);
                }
            }

            if (raw_min != out_min or raw_max != out_max)
            {
                printf("  column %zu: raw [%f, %f] out [%f, %f]\n", c, raw_min, raw_max, out_min, out_max);
                return false;
            }
        }
        return true;
    }
}

bool test_pyramid_extrema()
{
    std::mt19937 rng{42};
    for (std::size_t n : {1u, 2u, 7u, 8u, 9u, 63u, 64u, 65u, 513u, 4097u, 100003u})
    {
        auto raw = make_serie(n, static_cast<uint32_t>(n));
        MinMaxPyramid pyramid{std::vector<Point>{raw}};

        std::uniform_int_distribution<std::size_t> pick{0, n - 1};
        for (int trial = 0; trial < 2000; ++trial)
        {
            std::size_t a = pick(rng);
            std::size_t b = pick(rng);
            if (a > b)
            {
                std::swap(a, b);
            }
            ++b;

            std::size_t min_index;
            std::size_t max_index;
            pyramid.extrema(a, b, min_index, max_index);

            auto cmp = [](Point const& l, Point const& r) { return l.y < r.y; };
            auto expected_min = std::min_element(raw.begin() + static_cast<std::ptrdiff_t>(a), raw.begin() + static_cast<std::ptrdiff_t>(b), cmp);
            auto expected_max = std::max_element(raw.begin() + static_cast<std::ptrdiff_t>(a), raw.begin() + static_cast<std::ptrdiff_t>(b), cmp);

            CHECK(min_index >= a and min_index < b, "min index out of range");
            CHECK(max_index >= a and max_index < b, "max index out of range");
            CHECK(raw[min_index].y == expected_min->y, "wrong min");
            CHECK(raw[max_index].y == expected_max->y, "wrong max");
        }
    }
    return true;
}

bool test_pyramid_keeps_outliers()
{
    // 1M samples with patterns LTTB is known to lose: bursts of consecutive spikes,
    // spike + dip pairs within a few samples, and a spike on the second to last sample.
    constexpr std::size_t N = 1'000'000;
    auto raw = make_serie(N, 7);
    std::mt19937 rng{3};
    std::uniform_int_distribution<std::size_t> where{10, N - 100};
    std::uniform_real_distribution<double> height{2.0, 50.0};
    for (int burst = 0; burst < 40; ++burst)
    {
        std::size_t at = where(rng);
        for (std::size_t k = 0; k < 10 and at + k * 37 < N; ++k)
        {
            raw[at + k * 37].y = height(rng);
        }
    }
    for (int pair = 0; pair < 200; ++pair)
    {
        std::size_t at = where(rng);
        raw[at].y = height(rng);
        raw[at + 3].y = -height(rng);
    }
    raw[N - 2].y = 99.0;

    MinMaxPyramid pyramid{std::vector<Point>{raw}};

    struct View
    {
        double x_min;
        double x_max;
        std::size_t columns;
    };
    View views[] =
    {
        {raw.front().x, raw.back().x, 1500},
        {-10.0, 2000.0, 1500},
        {100.0, 400.0, 1920},
        {123.456, 123.789, 800},
        {999.0, 1000.5, 1000},
        {500.0, 500.002, 1500},
    };

    std::vector<Point> out;
    for (auto const& v : views)
    {
        pyramid.downsample(v.x_min, v.x_max, v.columns, out);

        bool sorted = std::is_sorted(out.begin(), out.end(), [](Point const& a, Point const& b) { return a.x < b.x; });
        CHECK(sorted, "output not sorted by x");
        CHECK(out.size() <= v.columns * 4 + 2, "output too large");
        CHECK(keeps_column_extrema(raw, out, v.x_min, v.x_max, v.columns), "a column extremum was lost");
    }

    pyramid.downsample(raw.front().x, raw.back().x, 1500, out);
    double out_max = std::numeric_limits<double>::lowest();
    for (auto const& p : out)
    {
        out_max = std::max(out_max, p.y);
    }
    CHECK(out_max == 99.0, "global max lost");
    return true;
}

bool test_pyramid_visible_range()
{
    std::vector<Point> raw{{1.0, 0.0}, {2.0, 0.0}, {3.0, 0.0}, {4.0, 0.0}};
    MinMaxPyramid pyramid{std::vector<Point>{raw}};

    std::size_t first;
    std::size_t last;

    pyramid.visible_range(2.0, 3.0, first, last);
    CHECK(first == 0 and last == 4, "neighbors not included");

    pyramid.visible_range(2.5, 2.6, first, last);
    CHECK(first == 1 and last == 3, "range between two points");

    pyramid.visible_range(10.0, 20.0, first, last);
    CHECK(first == 3 and last == 4, "range after data");

    pyramid.visible_range(-20.0, -10.0, first, last);
    CHECK(first == 0 and last == 1, "range before data");

    std::vector<Point> out;
    pyramid.downsample(10.0, 20.0, 100, out);
    CHECK(out.size() == 1 and out[0].x == 4.0, "downsample after data");

    pyramid.downsample(-20.0, -10.0, 100, out);
    CHECK(out.size() == 1 and out[0].x == 1.0, "downsample before data");

    pyramid.downsample(2.0, 2.0, 100, out);
    CHECK(out.size() == 3 and out[1].x == 2.0, "zero width view");

    pyramid.downsample(0.0, 4.0, 1, out);
    CHECK(out.size() == 2 and out.front().x == 1.0 and out.back().x == 4.0, "single column, point at x_max kept");

    MinMaxPyramid duplicates{std::vector<Point>{{1.0, 0.0}, {2.0, 1.0}, {2.0, 9.0}, {2.0, -9.0}, {3.0, 0.0}}};
    duplicates.downsample(0.0, 4.0, 2, out);
    double out_min = std::numeric_limits<double>::max();
    double out_max = std::numeric_limits<double>::lowest();
    for (auto const& p : out)
    {
        out_min = std::min(out_min, p.y);
        out_max = std::max(out_max, p.y);
    }
    CHECK(out_min == -9.0 and out_max == 9.0, "duplicate x extrema");

    MinMaxPyramid empty;
    empty.downsample(0.0, 1.0, 100, out);
    CHECK(out.empty(), "downsample of empty serie");
    return true;
}

bool test_pyramid_envelope()
{
    constexpr std::size_t N = 1'000'000;
    auto raw = make_serie(N, 11);
    std::mt19937 rng{5};
    std::uniform_int_distribution<std::size_t> where{10, N - 10};
    for (int spike = 0; spike < 300; ++spike)
    {
        raw[where(rng)].y = 50.0;
        raw[where(rng)].y = -50.0;
    }
    MinMaxPyramid pyramid{std::vector<Point>{raw}};

    struct View
    {
        double x_min;
        double x_max;
        std::size_t columns;
    };
    View views[] =
    {
        {raw.front().x, raw.back().x, 1500},
        {123.456, 123.789, 800},
        {-10.0, 2000.0, 1000},
        {500.0, 500.002, 1500},
    };

    std::vector<MinMaxPyramid::Column> out;
    for (auto const& v : views)
    {
        pyramid.envelope(v.x_min, v.x_max, v.columns, out);
        CHECK(out.size() <= v.columns + 2, "envelope too large");
        bool sorted = std::is_sorted(out.begin(), out.end(),
            [](MinMaxPyramid::Column const& a, MinMaxPyramid::Column const& b) { return a.x < b.x; });
        CHECK(sorted, "envelope not sorted by x");

        // Brute force over the same columns; neighbors outside the view are single samples at both ends.
        std::vector<MinMaxPyramid::Column> expected;
        auto first = std::lower_bound(raw.begin(), raw.end(), v.x_min, [](Point const& p, double x) { return p.x < x; });
        if (first != raw.begin())
        {
            Point const& p = *std::prev(first);
            expected.push_back({p.x, p.y, p.y, p.y, p.x});
        }
        double width = (v.x_max - v.x_min) / static_cast<double>(v.columns);
        auto it = first;
        for (std::size_t c = 0; c < v.columns; ++c)
        {
            double hi = v.x_min + width * static_cast<double>(c + 1);
            bool last = c + 1 == v.columns;
            double lo_y = std::numeric_limits<double>::max();
            double hi_y = std::numeric_limits<double>::lowest();
            double sum = 0;
            std::size_t count = 0;
            double x_first = 0;
            double x_last = 0;
            double x_max = 0;
            while (it != raw.end() and (it->x < hi or (last and it->x <= v.x_max)))
            {
                if (count == 0)
                {
                    x_first = it->x;
                }
                x_last = it->x;
                lo_y = std::min(lo_y, it->y);
                if (it->y > hi_y)
                {
                    hi_y = it->y;
                    x_max = it->x;
                }
                sum += it->y;
                ++count;
                ++it;
            }
            if (count > 0)
            {
                expected.push_back({(x_first + x_last) * 0.5, lo_y, hi_y, sum / static_cast<double>(count), x_max});
            }
        }
        if (it != raw.end())
        {
            expected.push_back({it->x, it->y, it->y, it->y, it->x});
        }

        CHECK(expected.size() == out.size(), "envelope column count differs from brute force");
        for (std::size_t c = 0; c < out.size(); ++c)
        {
            CHECK(out[c].min == expected[c].min and out[c].max == expected[c].max, "envelope extrema differ from brute force");
            CHECK(std::abs(out[c].mean - expected[c].mean) <= 1e-9 * std::max(1.0, std::abs(expected[c].mean)), "envelope mean differs");
            CHECK(out[c].x == expected[c].x, "envelope column x differs");
            auto at_max = std::lower_bound(raw.begin(), raw.end(), out[c].max_x, [](Point const& p, double x) { return p.x < x; });
            CHECK(at_max != raw.end() and at_max->x == out[c].max_x and at_max->y == expected[c].max,
                  "envelope max_x is not the time of a column maximum");
        }
    }

    pyramid.envelope(raw.front().x, raw.back().x, 1500, out);
    double top = std::numeric_limits<double>::lowest();
    double bottom = std::numeric_limits<double>::max();
    for (auto const& c : out)
    {
        top = std::max(top, c.max);
        bottom = std::min(bottom, c.min);
    }
    CHECK(top == 50.0 and bottom == -50.0, "a spike was lost in the envelope");
    return true;
}

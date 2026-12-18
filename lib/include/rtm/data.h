#ifndef RTM_LIB_DATA_H
#define RTM_LIB_DATA_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "rtm/error.h"

namespace rtm
{
    struct Point
    {
        double x;
        double y;
    };

    // Points must be sorted by x.
    class MinMaxPyramid
    {
    public:
        MinMaxPyramid() = default;
        explicit MinMaxPyramid(std::vector<Point>&& points);

        std::vector<Point> const& points() const { return points_; }

        // [first, last) includes one neighbor outside [x_min, x_max] on each side when it exists.
        void visible_range(double x_min, double x_max, std::size_t& first, std::size_t& last) const;

        // Requires begin < end.
        void extrema(std::size_t begin, std::size_t end, std::size_t& min_index, std::size_t& max_index) const;

        // M4: first, lowest, highest and last point of each column, in x order.
        void downsample(double x_min, double x_max, std::size_t columns, std::vector<Point>& out) const;

        struct Column
        {
            double x;
            double min;
            double max;
            double mean;
            double max_x;
        };
        // Same columns as downsample(): min and max are the exact extrema of each column.
        void envelope(double x_min, double x_max, std::size_t columns, std::vector<Column>& out) const;

    private:
        static constexpr std::size_t FANOUT = 16;

        struct Extrema
        {
            double min_y;
            double max_y;
            std::size_t min;
            std::size_t max;
            double sum;
        };

        Extrema point_extrema(std::size_t index) const;
        static void merge(Extrema& result, Extrema const& other);
        Extrema range(std::size_t begin, std::size_t end) const;

        // Calls visit(begin, end) for each non-empty column, after cropping the neighbors outside
        // [x_min, x_max]; before and after are those neighbors, or points_.size() when absent.
        template<typename Visit>
        void for_each_column(double x_min, double x_max, std::size_t columns,
                             std::size_t& before, std::size_t& after, Visit&& visit) const;

        std::vector<Point> points_;

        // levels_[k][b] covers the raw points [b * FANOUT^(k+1), (b+1) * FANOUT^(k+1))
        std::vector<std::vector<Extrema>> levels_;
    };
}

#endif

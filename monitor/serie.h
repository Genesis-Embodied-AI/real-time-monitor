#ifndef RTM_MONITOR_SERIE_H
#define RTM_MONITOR_SERIE_H

#include <imgui.h>
#include <implot.h>
#include <string>
#include <vector>

#include "rtm/data.h"
#include "rtm/os/time.h"

namespace rtm
{
    ImVec4 generate_random_color();

    struct Statistics
    {
        bool   valid{false};
        double min{0};
        double max{0};
        double average{0};
        double rms{0};
        double standard_deviation{0};
        bool has_deadline{false};
        std::size_t count{0};
        std::size_t late{0};
    };

    class Serie
    {
    public:
        Serie(std::string const& name, std::vector<Point>&& raw_serie, ImVec4 color);

        // One segment per recording of the same source (e.g. blackbox snippets): each one is drawn
        // as its own line under the same plot item, so nothing is drawn between them.
        Serie(std::string const& name, std::vector<std::vector<Point>>&& segments, ImVec4 color);
        ~Serie() = default;

        // Returns true when downsampled. A hidden serie only registers its legend entry.
        // ImPlot treats NaN as missing data when a relative sample has no period.
        // envelope: a min-max band and the mean per column instead of the exact M4 line.
        bool plot(bool visible, bool relative = false, bool envelope = false);

        struct Nearby
        {
            Point highest{0, 0};
            Point lowest{0, 0};
            bool within{false};  // Otherwise both points are the sample nearest in x.
        };

        // The extremes of the samples within radius_px of the mouse in x. False on an empty serie. Call inside a plot.
        bool find_near(ImVec2 mouse_px, float radius_px, Nearby& out) const;

        std::string const& name() const;

        // name() plus a "[N snippets]" marker when the curve fuses several recordings.
        std::string label() const;
        std::size_t segment_count() const { return segments_.size(); }
        std::string const& original_name() const { return name_; }

        // "<display>###<original>#<uid>": stable across renames, unique across files sharing a task name.
        std::string const& plot_id() const;
        uint64_t uid() const { return uid_; }

        std::string const& display_name() const { return display_name_; }
        void set_display_name(std::string const& n);

        int32_t display_weight() const { return display_weight_; }
        void set_display_weight(int32_t w) { display_weight_ = w; }

        // Declared task period as a step function: {time (s), period (ms)} from each change on; 0 = unknown.
        void set_periods(std::vector<Point>&& periods) { periods_ = std::move(periods); }
        // One known period is enough.
        bool has_periods() const;
        double period_at(double x) const;  // 0 when unknown
        std::vector<Point> const& periods() const { return periods_; }

        void plot_deadline(double factor, bool relative = false) const;
        // Late samples or columns, in every display: red line around them and a tick along the top of the plot.
        void plot_misses(double factor, bool relative);


        Statistics compute_statistics(double begin, double end, double deadline_factor) const;
        ImVec4 const& color() const { return color_; }

        // Segments are visited in time order, with no samples between them.
        template<typename Fn>
        void for_each_segment(Fn&& fn) const
        {
            for (auto const& segment : segments_)
            {
                fn(segment.data);
            }
        }

    private:
        void update_plot_id();

        ImVec4 color_;

        std::string name_;
        std::string display_name_;
        std::string plot_id_;
        uint64_t uid_;
        int32_t display_weight_{0};

        struct Segment
        {
            MinMaxPyramid data;

            std::vector<Point> reduced;
            double reduced_x_min{0};
            double reduced_x_max{0};
            std::size_t reduced_columns{0};
            bool reduced_relative{false};

            std::vector<MinMaxPyramid::Column> envelope;
            double envelope_x_min{0};
            double envelope_x_max{0};
            std::size_t envelope_columns{0};
            bool envelope_relative{false};
            bool envelope_drawn{false};
            Point const* drawn{nullptr};
            std::size_t drawn_count{0};
        };

        bool plot_segment(Segment& segment, ImPlotRect const& limits, std::size_t columns, bool relative, bool envelope);
        void plot_envelope(Segment& segment, ImPlotRect const& limits, std::size_t columns, bool relative);
        void envelope_relative(Segment& segment, ImPlotRect const& limits, std::size_t columns) const;
        void downsample_relative(Segment& segment, ImPlotRect const& limits, std::size_t columns) const;
        void plot_points(Point const* points, std::size_t count, bool relative) const;
        double last_x() const;

        // Sorted by their first point.
        std::vector<Segment> segments_;

        std::vector<Point> periods_;
    };
}

#endif

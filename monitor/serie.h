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
    };

    class Serie
    {
    public:
        Serie(std::string const& name, std::vector<Point>&& raw_serie, ImVec4 color);
        ~Serie() = default;

        // Returns true when downsampled. A hidden serie only registers its legend entry.
        // envelope: a min-max band and the mean per column instead of the exact M4 line.
        bool plot(bool visible, bool envelope);

        // Falls back to the point nearest in x when none is within the radius. Call inside a plot.
        bool find_highest_near(ImVec2 mouse_px, float radius_px, Point& out) const;

        std::string const& name() const;
        std::string const& original_name() const { return name_; }

        // "<display>###<original>#<uid>": stable across renames, unique across files sharing a task name.
        std::string const& plot_id() const;

        std::string const& display_name() const { return display_name_; }
        void set_display_name(std::string const& n);

        int32_t display_weight() const { return display_weight_; }
        void set_display_weight(int32_t w) { display_weight_ = w; }

        Statistics compute_statistics(double begin, double end) const;
        ImVec4 const& color() const { return color_; }

    private:
        void update_plot_id();

        ImVec4 color_;

        std::string name_;
        std::string display_name_;
        std::string plot_id_;
        uint64_t uid_;
        int32_t display_weight_{0};

        MinMaxPyramid data_;

        std::vector<Point> reduced_;
        double reduced_x_min_{0};
        double reduced_x_max_{0};
        std::size_t reduced_columns_{0};

        std::vector<MinMaxPyramid::Column> envelope_;
        double envelope_x_min_{0};
        double envelope_x_max_{0};
        std::size_t envelope_columns_{0};
    };
}

#endif

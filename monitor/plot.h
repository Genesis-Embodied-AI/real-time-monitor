#ifndef RTM_MONITOR_PLOT_H
#define RTM_MONITOR_PLOT_H

#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <unordered_map>
#include <implot.h>

#include "serie.h"

namespace rtm
{
    class Plot
    {
    public:
        Plot(std::string const& name, std::string const& legend, float deadline_factor);
        void add_serie(std::shared_ptr<Serie> serie, milliseconds_f min_y, milliseconds_f max_y, nanoseconds begin, nanoseconds end, bool visible = true);
        void sort_series();

        void draw();
        void set_envelope(bool envelope) { envelope_ = envelope; }

    private:
        void draw_stats_panel();
        void draw_status_bar();

        void compute_stats_on_view_update();
        void draw_visibility_buttons();
        void draw_deadline_input();

        // Aggregate x/y bounds over currently-visible series, padded on Y by
        // Y_AXIS_MARGIN. Returns false if no series is visible (limits untouched).
        bool compute_visible_limits(double& x_min, double& x_max,
                                    double& y_min, double& y_max) const;

        std::string name_;
        std::string legend_;

        struct SerieBounds
        {
            seconds_f begin;
            seconds_f end;
            milliseconds_f min_y;
            milliseconds_f max_y;
            bool visible{true};
        };

        std::vector<std::shared_ptr<Serie>> series_;
        std::vector<SerieBounds> serie_bounds_;
        using StatisticsMap = std::unordered_map<Serie const*, Statistics>;
        StatisticsMap stats_;
        std::future<StatisticsMap> stats_future_;
        ImPlotRect old_limits_;
        bool stats_dirty_{true};
        bool envelope_{true};
        bool is_downsampled_{false};
        float deadline_factor_;

        enum class VisibilityRequest
        {
            NONE,
            SHOW_ALL,
            HIDE_ALL,
        };
        VisibilityRequest visibility_request_{VisibilityRequest::NONE};

        bool show_stats_{false};
        float stats_bar_width{250.0f};
        bool was_dragging_stats_bar{false};
    };
}

#endif

#ifndef RTM_MONITOR_PLOT_H
#define RTM_MONITOR_PLOT_H

#include <filesystem>
#include <functional>
#include <memory>
#include <implot.h>

#include "serie.h"

namespace rtm
{
    int format_duration(char* buff, int size, seconds_f duration, int precision = 3);
    // user_data points to a double in seconds per axis unit.
    int time_formatter(double value, char* buff, int size, void* user_data);

    // Both plots share the pinned sample.
    struct Pin
    {
        bool active{false};
        Serie const* serie{nullptr};
        Point point{0, 0};
    };

    struct PlotResult
    {
        bool downsampled{false};
        Serie const* clicked{nullptr};  // Null on drag.
    };

    class Plot
    {
    public:
        Plot(std::string const& name, std::string const& legend, float deadline_factor);
        void add_serie(std::shared_ptr<Serie> serie, milliseconds_f min_y, milliseconds_f max_y, nanoseconds begin, nanoseconds end, bool visible = true);
        void sort_series();
        std::size_t size() const { return series_.size(); }

        // Panning and zooming write back to the supplied X bounds.
        PlotResult draw(ImVec2 size, double* x_min, double* x_max, Serie const* focused, Pin& pin,
                        std::function<void()> const& overlay);

        // Aggregate x/y bounds over currently-visible series, padded on Y by
        // Y_AXIS_MARGIN. Returns false if no series is visible (limits untouched).
        bool compute_visible_limits(double& x_min, double& x_max,
                                    double& y_min, double& y_max) const;

        bool is_visible(Serie const* serie) const;
        void set_visible(Serie const* serie, bool visible);

        float deadline_factor() const { return deadline_factor_; }
        void set_deadline_factor(float factor);
        bool has_periods() const;
        char const* deadline_reason() const;

        // Changing either setting refits Y.
        void set_scale(bool relative, bool log_y);
        bool relative() const { return relative_; }
        // Min-max band and mean per pixel column instead of the exact line, when a column holds many samples.
        void set_envelope(bool envelope) { envelope_ = envelope; }
        bool envelope() const { return envelope_; }
        // Relative values are NaN when the period is unknown.
        double display_y(Serie const& serie, Point const& point) const;

        void fit_y() { fit_y_request_ = true; }
        void zoom_y(double y_min, double y_max);

        std::string const& name() const { return name_; }

    private:
        // on_curve: the mouse lies within the vertical span a serie covers near it, so a click is not on empty space.
        Serie const* draw_hover_tooltip(Pin const& pin, Point& hovered, bool& on_curve);
        void draw_pin(Pin const& pin);
        bool owns(Serie const* serie) const;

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
        float deadline_factor_;

        bool relative_{false};
        bool envelope_{true};
        bool log_y_{false};
        bool fit_y_request_{false};
        bool zoom_y_request_{false};
        double zoom_y_min_{0};
        double zoom_y_max_{0};
    };
}

#endif

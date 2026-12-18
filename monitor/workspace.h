#ifndef RTM_MONITOR_WORKSPACE_H
#define RTM_MONITOR_WORKSPACE_H

#include <memory>
#include <vector>

#include "editor.h"
#include "log.h"
#include "plot.h"

namespace rtm
{
    enum class Page
    {
        ANALYZE,
        METADATA,
        LOG,
    };

    enum class View
    {
        PERIOD,
        BUSY,
        BOTH,
    };

    enum class Kind
    {
        PERIOD,
        BUSY,
    };

    char const* kind_name(Kind kind);

    class Workspace
    {
    public:
        Workspace(Editor& editor, Plot& diff, Plot& up, Log& log);

        std::vector<CurveInfo>& curves() { return editor_.curves(); }
        std::vector<CurveInfo> const& curves() const { return editor_.curves(); }
        std::size_t size() const { return editor_.curves().size(); }

        // Refresh once per frame before reading rows.
        std::vector<std::size_t> const& rows() const { return rows_; }
        void refresh();

        std::vector<std::size_t> files_of(std::size_t index) const { return editor_.files_of(curves()[index]); }

        Editor& editor() { return editor_; }
        Log& log() const { return log_; }
        Plot& plot(Kind kind);
        Plot const& plot(Kind kind) const;

        std::shared_ptr<Serie> const& serie(std::size_t index, Kind kind) const;

        bool visible(std::size_t index) const;
        void set_visible(std::size_t index, bool visible);
        std::size_t visible_count() const;

        // -1 for an unknown series.
        int index_of(Serie const* serie) const;

        bool has_focus() const;
        CurveInfo* focused_curve();
        void focus(int index);

        // BOTH reports PERIOD.
        Kind primary_kind() const;
        bool shows(Kind kind) const;

        // Call once per frame.
        void track_history();
        bool can_go_back() const { return not history_.empty(); }
        void go_back();

        void fit_x();
        void zoom_x(double x_min, double x_max);
        // Period is in milliseconds, or zero if unknown.
        void zoom_on(Kind kind, Point point, double period);
        bool range_ready() const { return range_ready_; }

        Page page{Page::ANALYZE};
        View view{View::PERIOD};
        bool relative{false};

        // In BOTH, set_log_y changes both plots.
        bool log_y() const { return log_y_of(primary_kind()); }
        bool log_y_of(Kind kind) const { return log_y_[static_cast<std::size_t>(kind)]; }
        void set_log_y(bool log);
        int focused{-1};
        bool focus_moved{false};

        Pin pin;

        // All plots share these X bounds.
        double x_min{0};
        double x_max{1};

    private:
        Editor& editor_;
        Log& log_;
        Plot& diff_;
        Plot& up_;
        bool range_ready_{false};
        bool log_y_[2]{false, false};

        struct Snapshot
        {
            double x_min{0};
            double x_max{0};
            View view{View::PERIOD};
            int focused{-1};

            bool operator==(Snapshot const& other) const;
        };
        Snapshot snapshot() const;

        std::vector<Snapshot> history_;
        Snapshot committed_;
        bool committed_valid_{false};
        Snapshot candidate_;
        double candidate_since_{0};
        bool restoring_{false};
        std::vector<std::size_t> rows_;
        std::size_t rows_built_for_{0};
    };
}

#endif

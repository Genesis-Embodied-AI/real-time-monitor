#ifndef RTM_MONITOR_CURVE_LIST_H
#define RTM_MONITOR_CURVE_LIST_H

#include <future>
#include <string>
#include <vector>

#include "workspace.h"

namespace rtm
{
    class CurveList
    {
    public:
        // Update every frame, even when hidden.
        void update(Workspace& workspace, bool list_shown);
        void draw(Workspace& workspace);

        void focus_filter() { focus_filter_ = true; }

        std::vector<std::size_t> const& ordered() const { return ordered_; }

    private:
        enum class Sort
        {
            WORST,
            WEIGHT,
            NAME,
        };

        struct Group
        {
            std::string name;
            std::vector<std::size_t> members;
            std::size_t shown{0};
        };

        struct Maximum
        {
            bool valid{false};
            Point point{0, 0};
        };

        struct LateRequest
        {
            Kind kind{Kind::PERIOD};
            double x_min{0};
            double x_max{0};
            float factor{0};
            std::size_t curves{0};

            bool operator==(LateRequest const& other) const;
        };

        // -1 means no declared period in the window.
        using LateCounts = std::vector<long long>;

        void update_maxima(Workspace const& workspace);
        void update_late_counts(Workspace const& workspace);
        void draw_sparkline(Workspace const& workspace, std::size_t index);
        void rebuild(Workspace const& workspace);
        void handle_shortcuts(Workspace& workspace, bool list_shown);
        bool matches(Workspace const& workspace, std::size_t index) const;
        Maximum const& maximum(Workspace const& workspace, std::size_t index) const;

        void draw_bulk_buttons(Workspace& workspace);
        void draw_group(Workspace& workspace, Group const& group);
        void draw_row(Workspace& workspace, std::size_t index);

        void set_visible(Workspace& workspace, std::vector<std::size_t> const& indices, bool visible);
        void only(Workspace& workspace, std::vector<std::size_t> const& indices);
        void invert(Workspace& workspace, std::vector<std::size_t> const& indices);
        void toggle_solo(Workspace& workspace, std::vector<std::size_t> const& keep, std::string const& key);
        void restore(Workspace& workspace);
        void focus_step(Workspace& workspace, int step);

        std::string filter_;
        bool focus_filter_{false};
        Sort sort_{Sort::WORST};

        std::vector<std::size_t> ordered_;
        std::vector<Group> groups_;
        std::vector<Maximum> max_period_;
        std::vector<Maximum> max_busy_;
        std::vector<std::vector<float>> spark_period_;
        std::vector<std::vector<float>> spark_busy_;
        bool show_sparkline_{true};
        bool show_late_{true};

        bool late_requested_once_{false};
        LateRequest late_requested_;
        LateRequest late_shown_;
        LateRequest late_wanted_;
        LateCounts late_;
        std::future<std::pair<LateRequest, LateCounts>> late_future_;

        bool solo_active_{false};
        std::string solo_key_;
        std::vector<bool> stash_;

        // Clearing this mode restores the saved visibility.
        bool only_matches_{false};
        std::vector<bool> only_stash_;
    };
}

#endif

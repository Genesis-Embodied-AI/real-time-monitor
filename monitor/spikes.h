#ifndef RTM_MONITOR_SPIKES_H
#define RTM_MONITOR_SPIKES_H

#include <future>
#include <map>
#include <set>
#include <vector>

#include "workspace.h"

namespace rtm
{
    class Spikes
    {
    public:
        // Update before drawing plots each Analyze frame.
        void update(Workspace& workspace);
        void draw(Workspace& workspace);

        // Requires the matching plot.
        void draw_marker(Kind kind, Plot const& plot) const;

    private:
        struct Spike
        {
            std::size_t curve;
            Kind kind;
            Point point;
            double median;
            double period;  // 0 when undeclared
            double deadline;  // Zero when no period is declared.
            double score;
        };

        // members[0] ranks highest. Other peaks lie within MERGE_TOLERANCE of it.
        struct Event
        {
            std::vector<Spike> members;
        };

        struct EventKey
        {
            std::size_t curve;
            Kind kind;
            double x;

            bool operator<(EventKey const& other) const;
        };

        struct Query
        {
            View view{View::PERIOD};
            bool focused_only{false};
            bool window{false};
            bool deadline{false};
            float late_factor{0};
            float overrun_factor{0};
            int focused{-1};
            std::vector<bool> visible;
            double x_min{0};
            double x_max{0};

            bool operator==(Query const& other) const;
        };

        struct Result
        {
            Query query;
            std::vector<Event> events;
            std::vector<std::pair<uint64_t, double>> medians;  // by Serie::uid()
        };

        Query current_query(Workspace const& workspace) const;
        void launch(Workspace const& workspace, Query const& query);
        void select(Workspace& workspace, int event, int member, bool zoom);
        Spike const* selected_spike() const;
        void draw_cells(Workspace& workspace, Spike const& spike, bool both, bool member);

        bool focused_only_{false};
        bool window_{false};
        bool deadline_{false};

        bool queried_once_{false};
        Query queried_;
        std::future<Result> future_;
        std::vector<Event> events_;
        std::set<EventKey> expanded_;
        std::map<uint64_t, double> medians_;  // by Serie::uid()

        int selected_{-1};
        int selected_member_{0};
        std::string selected_label_;
        bool scroll_to_selected_{false};
        bool zoomed_{false};
        double zoom_x_min_{0};
        double zoom_x_max_{0};
    };
}

#endif

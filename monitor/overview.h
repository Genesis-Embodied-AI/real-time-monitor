#ifndef RTM_MONITOR_OVERVIEW_H
#define RTM_MONITOR_OVERVIEW_H

#include <vector>

#include "workspace.h"

namespace rtm
{
    class Overview
    {
    public:
        void draw(Workspace& workspace, float height);

    private:
        enum class Drag
        {
            NONE,
            PAN,
            LEFT,
            RIGHT,
            SWEEP,
        };

        struct Key
        {
            std::size_t columns{0};
            Kind kind{Kind::PERIOD};
            float factor{0};
            std::vector<bool> visible;

            bool operator==(Key const& other) const;
        };

        void rebuild(Workspace const& workspace, Key const& key);

        Key key_;
        bool built_{false};
        double run_min_{0};
        double run_max_{1};
        std::vector<double> maxima_;
        std::vector<bool> late_;
        double y_low_{0};
        double y_high_{0};

        Drag drag_{Drag::NONE};
        double press_x_{0};
        double press_min_{0};
        double press_max_{0};
    };
}

#endif

#ifndef RTM_MONITOR_INSPECTOR_H
#define RTM_MONITOR_INSPECTOR_H

#include <future>

#include "distribution.h"
#include "workspace.h"

namespace rtm
{
    class Inspector
    {
    public:
        void draw(Workspace& workspace);

    private:
        struct Request
        {
            int curve{-1};
            double begin{0};
            double end{0};
            float late_factor{0};
            float overrun_factor{0};

            bool operator==(Request const& other) const;
        };

        struct Result
        {
            Request request;
            Distribution period;
            Distribution busy;
        };

        void update_statistics(Workspace& workspace);
        void draw_header(Workspace& workspace, CurveInfo const& curve);
        void draw_statistics(Workspace& workspace);
        void draw_histogram(Workspace& workspace);
        void draw_metadata(Workspace& workspace, CurveInfo& curve);

        bool whole_run_{false};
        Kind histogram_kind_{Kind::PERIOD};
        bool requested_once_{false};
        Request requested_;
        Request wanted_;
        Result result_;
        bool has_result_{false};
        std::future<Result> future_;
    };
}

#endif

#ifndef RTM_MONITOR_SHELL_H
#define RTM_MONITOR_SHELL_H

#include "curve_list.h"
#include "inspector.h"
#include "log.h"
#include "log_page.h"
#include "metadata_page.h"
#include "overview.h"
#include "spikes.h"
#include "workspace.h"

namespace rtm
{
    class Shell
    {
    public:
        Shell(Editor& editor, Plot& diff, Plot& up, Log& log);
        void draw();
        void open_shortcuts() { show_shortcuts_ = true; }
        void open_about() { show_about_ = true; }

    private:
        void handle_shortcuts();
        void draw_top_bar();
        void draw_curve_panel();
        void draw_analyze();
        void draw_plots(float height);
        void draw_plot(Kind kind, float height);
        void draw_footer();
        void draw_status_corner();
        void draw_shortcuts_modal();
        void draw_about_modal();

        Workspace workspace_;
        CurveList curve_list_;
        Inspector inspector_;
        Spikes spikes_;
        Overview overview_;
        MetadataPage metadata_page_;
        Log& log_;
        LogPage log_page_;
        bool show_left_{true};
        float left_width_;
        float right_width_;
        float spikes_height_{220.0f};
        bool downsampled_{false};
        bool show_shortcuts_{false};
        bool show_about_{false};
        std::size_t selected_license_{0};
    };
}

#endif

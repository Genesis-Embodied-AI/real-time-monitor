#ifndef RTM_MONITOR_MAIN_WINDOW_H
#define RTM_MONITOR_MAIN_WINDOW_H

#include <string>
#include <vector>
#include "rtm/parser.h"
#include "editor.h"
#include "plot.h"

namespace rtm
{
    class MainWindow
    {
    public:
        void load_dataset(std::vector<std::filesystem::path> const& inputs);

        void draw();

    private:
        struct LoadedCurve
        {
            std::vector<std::string> paths;
            std::vector<TickHeader> headers;
            TickMetadata metadata;
            std::shared_ptr<Serie> diff;
            std::shared_ptr<Serie> up;
            milliseconds_f diff_min;
            milliseconds_f diff_max;
            milliseconds_f up_min;
            milliseconds_f up_max;
            nanoseconds begin;
            nanoseconds end;
        };

        struct ParsedFile;

        // Thread-safe: touch no MainWindow state.
        static ParsedFile parse_file(std::string const& path);
        static LoadedCurve build_curve(std::vector<ParsedFile>&& files, ImVec4 color);
        void add_curve(LoadedCurve&& curve);

        void draw_migration_modal();

        Plot diff_{"Times Diff", "jitter (ms)",  1.5f};
        Plot up_  {"Times Up",   "up time (ms)", 1.0f};
        Editor editor_{diff_, up_};
        bool envelope_{true};
        std::vector<std::string> pending_migration_;
    };
}

#endif

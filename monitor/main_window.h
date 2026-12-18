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
        struct LoadedFile
        {
            std::string path;
            int missing_major{0};
            bool empty{false};
            TickHeader header;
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

        // Thread-safe: touches no MainWindow state.
        static LoadedFile parse_file(std::string const& path, ImVec4 color);

        // Returns the number of protocol major versions the file is behind (0 when added).
        int add_file(LoadedFile&& file);
        void draw_migration_modal();

        Plot diff_{"Times Diff", "jitter (ms)",  1.5f};
        Plot up_  {"Times Up",   "up time (ms)", 1.0f};
        Editor editor_{diff_, up_};
        bool envelope_{true};
        std::vector<std::string> pending_migration_;
    };
}

#endif

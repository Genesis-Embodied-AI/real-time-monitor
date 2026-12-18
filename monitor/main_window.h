#ifndef RTM_MONITOR_MAIN_WINDOW_H
#define RTM_MONITOR_MAIN_WINDOW_H

#include <string>
#include <vector>
#include "rtm/parser.h"
#include "editor.h"
#include "log.h"
#include "plot.h"
#include "shell.h"

namespace rtm
{
    class MainWindow
    {
    public:
        void load_dataset(std::vector<std::filesystem::path> const& inputs);

        void draw();

        // Unsaved edits can defer closing until the user responds.
        bool request_quit();
        bool quit_confirmed() const { return quit_confirmed_; }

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
            std::vector<LogMessage> messages;
        };

        struct ParsedFile;
        // Thread-safe: they touch no MainWindow state.
        static ParsedFile parse_file(std::string const& path);
        static LoadedCurve build_curve(std::vector<ParsedFile>&& files, ImVec4 color);
        void add_parsed(std::vector<ParsedFile>&& files);
        void add_curve(LoadedCurve&& curve);

        void draw_migration_modal();
        void draw_quit_modal();

        Plot diff_{"Period (times diff)", "jitter (ms)",  1.5f};
        Plot up_  {"Busy (times up)",     "up time (ms)", 1.0f};
        Log log_;
        Editor editor_{diff_, up_, log_};
        Shell shell_{editor_, diff_, up_, log_};
        std::vector<std::string> pending_migration_;
        bool quit_prompt_{false};
        bool quit_confirmed_{false};
        bool quit_after_save_{false};  // Waits for the repair and error modals of a "Save and quit".
    };
}

#endif

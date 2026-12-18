#ifndef RTM_MONITOR_EDITOR_H
#define RTM_MONITOR_EDITOR_H

#include <memory>
#include <string>
#include <vector>

#include "rtm/metadata.h"
#include "rtm/parser.h"
#include "log.h"
#include "plot.h"

namespace rtm
{
    struct CurveInfo
    {
        std::string path;
        TickHeader header;
        std::shared_ptr<Serie> diff;
        std::shared_ptr<Serie> up;
        bool default_visible = true;
        // True when the editor's in-memory metadata differs from the copy on
        // disk (i.e. the user edited a field but has not pressed Save yet).
        bool dirty = false;
        // Last metadata on disk for this file.
        TickMetadata saved;
        // Last metadata shared by all files of this curve.
        TickMetadata baseline;
    };

    class Editor
    {
    public:
        Editor(Plot& diff, Plot& up, Log& log);

        void add_curve(std::string const& path, TickHeader const& header,
                       std::shared_ptr<Serie> diff, std::shared_ptr<Serie> up,
                       bool default_visible = true);

        std::vector<CurveInfo>& curves() { return curves_; }
        std::vector<CurveInfo> const& curves() const { return curves_; }

        void set_display_name(CurveInfo& curve, std::string const& name);
        void set_display_weight(CurveInfo& curve, int32_t weight);
        void set_default_visible(CurveInfo& curve, bool visible);
        bool read_only(CurveInfo const& curve) const;
        char const* read_only_reason(CurveInfo const& curve) const;
        // Fused snippets count once.
        std::size_t dirty_count() const;

        // Each row indexes the first file of a curve.
        std::vector<std::size_t> rows() const;
        std::vector<std::size_t> files_of(CurveInfo const& curve) const;
        // One unsaved snippet makes the whole curve unsaved.
        bool unsaved(CurveInfo const& curve) const;

        void save();
        void revert();
        bool busy() const { return not pending_repairs_.empty() or not save_errors_.empty(); }
        // Call every frame.
        void draw_modals();

    private:
        void draw_repair_modal();
        void draw_error_modal();
        void save_all();
        // Attempts to open `curve.path` read-write and persist metadata.
        // Returns true on success; on failure, appends the filename + reason
        // to save_errors_ so the user is notified via the error modal.
        // Positive repair_at gives the offset for the missing end marker.
        bool save_curve(CurveInfo& curve, int64_t repair_at);
        void update_baselines();

        void mark_dirty(CurveInfo const& curve);

        Plot& diff_plot_;
        Plot& up_plot_;
        Log& log_;

        std::vector<CurveInfo> curves_;

        // Curves that require sentinel repair before metadata can be written,
        // collected during save_all() and resolved by the repair modal.
        struct PendingRepair
        {
            int idx;
            int64_t eof_pos;
        };
        std::vector<PendingRepair> pending_repairs_;

        // Error messages accumulated during the most recent save pass, shown
        // to the user via draw_error_modal(). Cleared when the user dismisses.
        std::vector<std::string> save_errors_;
    };
}

#endif

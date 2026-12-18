#ifndef RTM_MONITOR_METADATA_PAGE_H
#define RTM_MONITOR_METADATA_PAGE_H

#include <string>
#include <vector>

#include "workspace.h"

namespace rtm
{
    class MetadataPage
    {
    public:
        // Use the curve list's filtered row order.
        void draw(Workspace& workspace, std::vector<std::size_t> const& sorted_rows);

    private:
        void draw_toolbar(Workspace& workspace, std::vector<std::size_t> const& rows);
        void draw_row(Workspace& workspace, std::size_t index);
        void apply_prefix(Workspace& workspace, std::vector<std::size_t> const& rows);

        enum class Field
        {
            NONE,
            NAME,
            WEIGHT,
            SHOWN,
        };

        void handle_row_keys(std::vector<std::size_t> const& rows);
        void focus_if_requested(std::size_t index, Field field);
        void track(std::size_t index, Field field);

        std::string prefix_;
        std::vector<std::size_t> frozen_rows_;
        bool editing_{false};

        Field active_field_{Field::NONE};
        std::size_t active_index_{0};
        Field focus_field_{Field::NONE};
        std::size_t focus_index_{0};
    };
}

#endif

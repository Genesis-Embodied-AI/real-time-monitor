#ifndef RTM_MONITOR_WIDGETS_H
#define RTM_MONITOR_WIDGETS_H

#include <string>
#include <imgui.h>

namespace rtm
{
    float splitter_thickness();

    // from_end reverses the drag direction.
    void vertical_splitter(char const* id, float& size, float min_size, float max_size, float height, bool from_end);
    void horizontal_splitter(char const* id, float& size, float min_size, float max_size, bool from_end);

    bool input_string(char const* label, std::string& value, ImGuiInputTextFlags flags = 0);
    bool input_string_with_hint(char const* label, char const* hint, std::string& value, ImGuiInputTextFlags flags = 0);

    // Shortcuts stay disabled on the frame a popup closes.
    bool shortcuts_enabled();
    // Call once at the end of each frame.
    void end_shortcut_frame();

    // Follows the active keyboard layout.
    bool typed(ImWchar c);

    void right_aligned_text(char const* text);

    bool contains_ignore_case(std::string const& haystack, std::string const& needle);
}

#endif

#include <algorithm>
#include <cctype>

#include "theme.h"
#include "widgets.h"

namespace rtm
{
    namespace
    {
        int input_string_resize(ImGuiInputTextCallbackData* data)
        {
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                auto* str = static_cast<std::string*>(data->UserData);
                str->resize(static_cast<std::size_t>(data->BufTextLen));
                data->Buf = str->data();
            }
            return 0;
        }

        float clamp_size(float value, float min_size, float max_size)
        {
            if (max_size < min_size)
            {
                max_size = min_size;
            }
            return std::clamp(value, min_size, max_size);
        }

        void splitter_feedback(bool vertical)
        {
            ImU32 color = ImGui::GetColorU32(ImGuiCol_Separator);
            if (ImGui::IsItemActive())
            {
                color = ImGui::GetColorU32(ImGuiCol_SeparatorActive);
            }
            else if (ImGui::IsItemHovered())
            {
                color = ImGui::GetColorU32(ImGuiCol_SeparatorHovered);
            }

            if (ImGui::IsItemActive() or ImGui::IsItemHovered())
            {
                if (vertical)
                {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                else
                {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
                }
            }

            ImVec2 min = ImGui::GetItemRectMin();
            ImVec2 max = ImGui::GetItemRectMax();
            ImDrawList* draw_list = ImGui::GetWindowDrawList();
            if (vertical)
            {
                float x = (min.x + max.x) * 0.5f;
                draw_list->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), color);
            }
            else
            {
                float y = (min.y + max.y) * 0.5f;
                draw_list->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), color);
            }
        }
    }

    float splitter_thickness()
    {
        return ui::scaled(6.0f);
    }

    void vertical_splitter(char const* id, float& size, float min_size, float max_size, float height, bool from_end)
    {
        ImGui::InvisibleButton(id, ImVec2(splitter_thickness(), std::max(1.0f, height)));
        if (ImGui::IsItemActive())
        {
            float delta = ImGui::GetIO().MouseDelta.x;
            if (from_end)
            {
                delta = -delta;
            }
            size += delta;
        }
        size = clamp_size(size, min_size, max_size);
        splitter_feedback(true);
    }

    void horizontal_splitter(char const* id, float& size, float min_size, float max_size, bool from_end)
    {
        float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        ImGui::InvisibleButton(id, ImVec2(width, splitter_thickness()));
        if (ImGui::IsItemActive())
        {
            float delta = ImGui::GetIO().MouseDelta.y;
            if (from_end)
            {
                delta = -delta;
            }
            size += delta;
        }
        size = clamp_size(size, min_size, max_size);
        splitter_feedback(false);
    }

    bool input_string(char const* label, std::string& value, ImGuiInputTextFlags flags)
    {
        flags |= ImGuiInputTextFlags_CallbackResize;
        return ImGui::InputText(label, value.data(), value.capacity() + 1,
                                flags, input_string_resize, &value);
    }

    bool input_string_with_hint(char const* label, char const* hint, std::string& value, ImGuiInputTextFlags flags)
    {
        flags |= ImGuiInputTextFlags_CallbackResize;
        return ImGui::InputTextWithHint(label, hint, value.data(), value.capacity() + 1,
                                        flags, input_string_resize, &value);
    }

    namespace
    {
        bool popup_open_last_frame = false;

        bool any_popup_open()
        {
            return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        }
    }

    void end_shortcut_frame()
    {
        popup_open_last_frame = any_popup_open();
    }

    bool shortcuts_enabled()
    {
        if (ImGui::GetIO().WantTextInput)
        {
            return false;
        }
        // ImGui can close a popup with Escape before shortcuts see the same keypress.
        return not popup_open_last_frame and not any_popup_open();
    }

    bool typed(ImWchar c)
    {
        if (not shortcuts_enabled())
        {
            return false;
        }
        ImGuiIO const& io = ImGui::GetIO();
        for (int i = 0; i < io.InputQueueCharacters.Size; ++i)
        {
            if (io.InputQueueCharacters[i] == c)
            {
                return true;
            }
        }
        return false;
    }

    void right_aligned_text(char const* text)
    {
        ui::align_right(ImGui::CalcTextSize(text).x);
        ImGui::TextUnformatted(text);
    }

    bool contains_ignore_case(std::string const& haystack, std::string const& needle)
    {
        if (needle.empty())
        {
            return true;
        }
        auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
            [](char a, char b)
            {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            });
        return it != haystack.end();
    }
}

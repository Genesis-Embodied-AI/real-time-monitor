#ifndef RTM_MONITOR_THEME_H
#define RTM_MONITOR_THEME_H

#include <span>
#include <type_traits>

#include <imgui.h>

namespace rtm::ui
{
    namespace colour
    {
        constexpr ImU32 BACKGROUND = IM_COL32(13, 15, 18, 255);
        constexpr ImU32 VIEW = IM_COL32(11, 12, 14, 255);
        constexpr ImU32 BAR = IM_COL32(18, 20, 23, 255);
        constexpr ImU32 PANEL = IM_COL32(22, 25, 29, 255);
        constexpr ImU32 PANEL2 = IM_COL32(28, 32, 36, 255);
        constexpr ImU32 PANEL3 = IM_COL32(37, 42, 48, 255);
        constexpr ImU32 LINE = IM_COL32(47, 53, 60, 255);
        constexpr ImU32 INK = IM_COL32(232, 234, 237, 255);
        constexpr ImU32 MUTED = IM_COL32(163, 171, 182, 255);
        constexpr ImU32 DIM = IM_COL32(111, 119, 129, 255);
        constexpr ImU32 ACCENT = IM_COL32(90, 162, 255, 255);
        constexpr ImU32 ACCENT2 = IM_COL32(44, 107, 208, 255);
        constexpr ImU32 OK = IM_COL32(76, 195, 138, 255);
        constexpr ImU32 WARN = IM_COL32(242, 169, 59, 255);
        constexpr ImU32 BAD = IM_COL32(255, 111, 97, 255);
    }

    ImVec4 vec(ImU32 colour);

    void apply_theme(float scale);
    float scaled(float size);

    enum class Tone
    {
        idle,
        ok,
        warn,
        bad,
        busy,
    };

    ImU32 tone_colour(Tone tone);

    enum class Look
    {
        plain,
        primary,
        go,
        stop,
        ghost,
    };

    // A non-null reason disables the button and supplies its tooltip.
    bool button(char const* label, Look look = Look::plain, char const* reason = nullptr, char const* tooltip = nullptr);
    bool small_button(char const* label, Look look = Look::plain, char const* reason = nullptr, char const* tooltip = nullptr);

    // The last item receives the disabled tooltip.
    void begin_greyed(char const* reason);
    void end_greyed(char const* reason);

    void align_right(float width);
    void dot(Tone tone);
    bool pill(char const* text, Tone tone, bool clickable = false);
    void muted(char const* text);
    void note(char const* text);
    void heading(char const* text);
    void big(char const* text, ImU32 colour);

    void page_header(char const* title, char const* lead);
    void section(char const* title, char const* aside = nullptr);
    void row(char const* label, bool off = false);
    void end_row(char const* technical_name = nullptr);

    void begin_box(Tone tone, bool full_width = true);
    void end_box();
    void info(char const* text);

    template<typename E>
    struct Choice
    {
        E value;
        char const* label;
        char const* tooltip{nullptr};
        char const* reason{nullptr};
    };

    bool segment(char const* label, bool selected, char const* tooltip, char const* reason);

    template<typename E>
    bool segmented(char const* id, std::type_identity_t<std::span<Choice<E> const>> choices, E& value, char const* reason = nullptr)
    {
        bool changed = false;
        ImGui::PushID(id);
        ImGui::BeginGroup();
        for (Choice<E> const& choice : choices)
        {
            if (&choice != choices.data())
            {
                ImGui::SameLine(0.0f, scaled(2.0f));
            }
            char const* why = choice.reason;
            if (reason != nullptr)
            {
                why = reason;
            }
            if (segment(choice.label, choice.value == value, choice.tooltip, why) and choice.value != value)
            {
                value = choice.value;
                changed = true;
            }
        }
        ImGui::EndGroup();
        ImGui::PopID();
        return changed;
    }

    template<typename E>
    bool combo(char const* id, std::type_identity_t<std::span<Choice<E> const>> choices, E& value, char const* reason = nullptr)
    {
        Choice<E> const* current = nullptr;
        for (Choice<E> const& choice : choices)
        {
            if (choice.value == value)
            {
                current = &choice;
            }
        }
        char const* shown = "";
        if (current != nullptr)
        {
            shown = current->label;
        }
        bool changed = false;
        begin_greyed(reason);
        if (ImGui::BeginCombo(id, shown))
        {
            for (Choice<E> const& choice : choices)
            {
                begin_greyed(choice.reason);
                if (ImGui::Selectable(choice.label, choice.value == value) and choice.value != value)
                {
                    value = choice.value;
                    changed = true;
                }
                end_greyed(choice.reason);
                if (choice.reason == nullptr and choice.tooltip != nullptr)
                {
                    ImGui::SetItemTooltip("%s", choice.tooltip);
                }
            }
            ImGui::EndCombo();
        }
        end_greyed(reason);
        if (reason == nullptr and current != nullptr and current->tooltip != nullptr)
        {
            ImGui::SetItemTooltip("%s", current->tooltip);
        }
        return changed;
    }
}

#endif

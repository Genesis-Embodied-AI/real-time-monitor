#include <algorithm>
#include <cfloat>

#include <implot.h>

#include "theme.h"

namespace rtm::ui
{
    namespace
    {
        constexpr float LABEL_WIDTH = 112.0f;

        float scale_ = 1.0f;

        struct Box
        {
            ImDrawListSplitter splitter;
            Tone tone{Tone::idle};
            bool full_width{true};
            float right{0.0f};
            bool open{false};
        };

        Box box_;

        struct Colours
        {
            ImU32 text;
            ImU32 border;
            ImU32 fill;
        };

        Colours tone_colours(Tone tone)
        {
            switch (tone)
            {
                case Tone::ok:   { return {IM_COL32(159, 227, 192, 255), IM_COL32(40, 90, 64, 255), IM_COL32(21, 41, 31, 255)}; }
                case Tone::warn: { return {IM_COL32(243, 211, 155, 255), IM_COL32(107, 75, 23, 255), IM_COL32(42, 36, 23, 255)}; }
                case Tone::bad:  { return {IM_COL32(255, 180, 172, 255), IM_COL32(109, 42, 36, 255), IM_COL32(46, 21, 18, 255)}; }
                case Tone::busy: { return {IM_COL32(188, 215, 251, 255), IM_COL32(36, 70, 110, 255), IM_COL32(22, 38, 58, 255)}; }
                case Tone::idle: { return {colour::INK, colour::LINE, IM_COL32(18, 20, 23, 225)}; }
            }
            return {colour::INK, colour::LINE, IM_COL32(18, 20, 23, 225)};
        }

        struct Pushed
        {
            int colours{0};
        };

        Pushed push_look(Look look)
        {
            Pushed pushed;
            auto push = [&](ImGuiCol slot, ImU32 value)
            {
                ImGui::PushStyleColor(slot, value);
                ++pushed.colours;
            };
            switch (look)
            {
                case Look::primary:
                {
                    push(ImGuiCol_Button, colour::ACCENT2);
                    push(ImGuiCol_ButtonHovered, IM_COL32(53, 119, 220, 255));
                    push(ImGuiCol_ButtonActive, IM_COL32(63, 127, 224, 255));
                    push(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
                    break;
                }
                case Look::go:
                {
                    push(ImGuiCol_Button, IM_COL32(31, 107, 69, 255));
                    push(ImGuiCol_ButtonHovered, IM_COL32(37, 122, 80, 255));
                    push(ImGuiCol_ButtonActive, IM_COL32(44, 138, 90, 255));
                    push(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
                    break;
                }
                case Look::stop:
                {
                    push(ImGuiCol_Button, IM_COL32(122, 43, 38, 255));
                    push(ImGuiCol_ButtonHovered, IM_COL32(140, 50, 44, 255));
                    push(ImGuiCol_ButtonActive, IM_COL32(154, 58, 51, 255));
                    push(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
                    break;
                }
                case Look::ghost:
                {
                    push(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
                    break;
                }
                case Look::plain:
                {
                    break;
                }
            }
            return pushed;
        }

    }

    namespace
    {
        ImVec2 times(ImVec2 size, float scale)
        {
            return ImVec2(size.x * scale, size.y * scale);
        }
    }

    ImVec4 vec(ImU32 colour)
    {
        return ImGui::ColorConvertU32ToFloat4(colour);
    }

    float scaled(float size)
    {
        return size * scale_;
    }

    void apply_theme(float scale)
    {
        scale_ = scale;
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = scaled(8.0f);
        style.ChildRounding = 0.0f;
        style.PopupRounding = scaled(6.0f);
        style.FrameRounding = scaled(5.0f);
        style.GrabRounding = scaled(4.0f);
        style.TabRounding = scaled(6.0f);
        style.WindowPadding = ImVec2(scaled(14.0f), scaled(12.0f));
        style.FramePadding = ImVec2(scaled(8.0f), scaled(4.0f));
        style.ItemSpacing = ImVec2(scaled(8.0f), scaled(6.0f));
        style.ScrollbarSize = scaled(12.0f);
        style.DisabledAlpha = 0.42f;
        style.WindowBorderSize = 1.0f;
        style.ChildBorderSize = 1.0f;
        style.PopupBorderSize = 1.0f;

        ImVec4* colours = style.Colors;
        colours[ImGuiCol_Text] = vec(colour::INK);
        colours[ImGuiCol_TextDisabled] = vec(colour::DIM);
        colours[ImGuiCol_WindowBg] = vec(colour::PANEL);
        colours[ImGuiCol_ChildBg] = vec(IM_COL32(0, 0, 0, 0));
        colours[ImGuiCol_PopupBg] = vec(colour::PANEL2);
        colours[ImGuiCol_Border] = vec(colour::LINE);
        colours[ImGuiCol_FrameBg] = vec(colour::PANEL2);
        colours[ImGuiCol_FrameBgHovered] = vec(colour::PANEL3);
        colours[ImGuiCol_FrameBgActive] = vec(colour::PANEL3);
        colours[ImGuiCol_MenuBarBg] = vec(colour::BAR);
        colours[ImGuiCol_ScrollbarBg] = vec(IM_COL32(0, 0, 0, 0));
        colours[ImGuiCol_Button] = vec(colour::PANEL3);
        colours[ImGuiCol_ButtonHovered] = vec(IM_COL32(47, 53, 61, 255));
        colours[ImGuiCol_ButtonActive] = vec(IM_COL32(58, 65, 74, 255));
        colours[ImGuiCol_Header] = vec(colour::PANEL3);
        colours[ImGuiCol_HeaderHovered] = vec(IM_COL32(31, 36, 42, 255));
        colours[ImGuiCol_HeaderActive] = vec(IM_COL32(29, 51, 82, 255));
        colours[ImGuiCol_CheckMark] = vec(colour::ACCENT);
        colours[ImGuiCol_SliderGrab] = vec(colour::ACCENT);
        colours[ImGuiCol_SliderGrabActive] = vec(IM_COL32(130, 185, 255, 255));
        colours[ImGuiCol_Separator] = vec(colour::LINE);
        colours[ImGuiCol_Tab] = vec(colour::PANEL);
        colours[ImGuiCol_TabHovered] = vec(colour::PANEL3);
        colours[ImGuiCol_TabSelected] = vec(colour::VIEW);
        colours[ImGuiCol_TabSelectedOverline] = vec(colour::ACCENT);
        colours[ImGuiCol_TableHeaderBg] = vec(colour::PANEL2);
        colours[ImGuiCol_TableBorderLight] = vec(IM_COL32(34, 39, 44, 255));
        colours[ImGuiCol_TableBorderStrong] = vec(colour::LINE);
        colours[ImGuiCol_TableRowBgAlt] = vec(IM_COL32(255, 255, 255, 6));
        colours[ImGuiCol_PlotLines] = vec(colour::ACCENT);
        colours[ImGuiCol_PlotHistogram] = vec(colour::ACCENT);
        colours[ImGuiCol_ModalWindowDimBg] = vec(IM_COL32(4, 5, 7, 160));
        colours[ImGuiCol_TextSelectedBg] = vec(IM_COL32(44, 107, 208, 120));

        ImPlotStyle& plot_style = ImPlot::GetStyle();
        ImPlotStyle const plot_defaults;
        plot_style.LineWeight = plot_defaults.LineWeight * scale;
        plot_style.MarkerSize = plot_defaults.MarkerSize * scale;
        plot_style.MarkerWeight = plot_defaults.MarkerWeight * scale;
        plot_style.ErrorBarSize = plot_defaults.ErrorBarSize * scale;
        plot_style.ErrorBarWeight = plot_defaults.ErrorBarWeight * scale;
        plot_style.DigitalBitHeight = plot_defaults.DigitalBitHeight * scale;
        plot_style.DigitalBitGap = plot_defaults.DigitalBitGap * scale;
        plot_style.PlotBorderSize = plot_defaults.PlotBorderSize * scale;
        plot_style.MajorTickLen = times(plot_defaults.MajorTickLen, scale);
        plot_style.MinorTickLen = times(plot_defaults.MinorTickLen, scale);
        plot_style.MajorTickSize = times(plot_defaults.MajorTickSize, scale);
        plot_style.MinorTickSize = times(plot_defaults.MinorTickSize, scale);
        plot_style.MajorGridSize = times(plot_defaults.MajorGridSize, scale);
        plot_style.MinorGridSize = times(plot_defaults.MinorGridSize, scale);
        plot_style.PlotPadding = times(plot_defaults.PlotPadding, scale);
        plot_style.LabelPadding = times(plot_defaults.LabelPadding, scale);
        plot_style.LegendPadding = times(plot_defaults.LegendPadding, scale);
        plot_style.LegendInnerPadding = times(plot_defaults.LegendInnerPadding, scale);
        plot_style.LegendSpacing = times(plot_defaults.LegendSpacing, scale);
        plot_style.MousePosPadding = times(plot_defaults.MousePosPadding, scale);
        plot_style.AnnotationPadding = times(plot_defaults.AnnotationPadding, scale);
        plot_style.PlotDefaultSize = times(plot_defaults.PlotDefaultSize, scale);
        plot_style.PlotMinSize = times(plot_defaults.PlotMinSize, scale);

        ImVec4* plot = plot_style.Colors;
        plot[ImPlotCol_PlotBg] = vec(colour::VIEW);
        plot[ImPlotCol_FrameBg] = vec(colour::PANEL);
        plot[ImPlotCol_PlotBorder] = vec(colour::LINE);
        plot[ImPlotCol_AxisGrid] = vec(colour::LINE);
        plot[ImPlotCol_AxisTick] = vec(colour::LINE);
        plot[ImPlotCol_AxisText] = vec(colour::MUTED);
        plot[ImPlotCol_TitleText] = vec(colour::INK);
        plot[ImPlotCol_InlayText] = vec(colour::INK);
        plot[ImPlotCol_LegendBg] = vec(colour::PANEL2);
        plot[ImPlotCol_LegendBorder] = vec(colour::LINE);
        plot[ImPlotCol_LegendText] = vec(colour::INK);
        plot[ImPlotCol_Crosshairs] = vec(colour::MUTED);
        plot[ImPlotCol_AxisBgHovered] = vec(colour::PANEL3);
        plot[ImPlotCol_AxisBgActive] = vec(colour::PANEL3);
        plot[ImPlotCol_Selection] = vec(colour::ACCENT);
    }

    ImU32 tone_colour(Tone tone)
    {
        switch (tone)
        {
            case Tone::ok:   { return colour::OK; }
            case Tone::warn: { return colour::WARN; }
            case Tone::bad:  { return colour::BAD; }
            case Tone::busy: { return colour::ACCENT; }
            case Tone::idle: { return colour::DIM; }
        }
        return colour::DIM;
    }

    bool button(char const* label, Look look, char const* reason, char const* tooltip)
    {
        Pushed const pushed = push_look(look);
        ImGui::BeginDisabled(reason != nullptr);
        bool const clicked = ImGui::Button(label);
        ImGui::EndDisabled();
        ImGui::PopStyleColor(pushed.colours);
        if (reason != nullptr)
        {
            ImGui::SetItemTooltip("%s", reason);
        }
        else if (tooltip != nullptr)
        {
            ImGui::SetItemTooltip("%s", tooltip);
        }
        return clicked and reason == nullptr;
    }

    bool small_button(char const* label, Look look, char const* reason, char const* tooltip)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(scaled(7.0f), scaled(2.0f)));
        bool const clicked = button(label, look, reason, tooltip);
        ImGui::PopStyleVar();
        return clicked;
    }

    void begin_greyed(char const* reason)
    {
        ImGui::BeginDisabled(reason != nullptr);
    }

    void end_greyed(char const* reason)
    {
        ImGui::EndDisabled();
        if (reason != nullptr)
        {
            ImGui::SetItemTooltip("%s", reason);
        }
    }

    void align_right(float width)
    {
        float const room = ImGui::GetContentRegionAvail().x - width;
        if (room > 0.0f)
        {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + room);
        }
    }

    void dot(Tone tone)
    {
        float const radius = scaled(4.5f);
        float const height = ImGui::GetTextLineHeight();
        ImVec2 const at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + radius, at.y + height / 2.0f), radius, tone_colour(tone));
        ImGui::Dummy(ImVec2(2.0f * radius, height));
    }

    bool pill(char const* text, Tone tone, bool clickable)
    {
        Colours const colours = tone_colours(tone);
        ImVec2 const padding(scaled(9.0f), scaled(1.0f));
        ImVec2 const label = ImGui::CalcTextSize(text);
        ImVec2 const size(label.x + 2.0f * padding.x, label.y + 2.0f * padding.y);
        ImVec2 const at = ImGui::GetCursorScreenPos();
        bool clicked = false;
        if (clickable)
        {
            clicked = ImGui::InvisibleButton(text, size);
        }
        else
        {
            ImGui::Dummy(size);
        }
        ImDrawList* drawing = ImGui::GetWindowDrawList();
        ImVec2 const end(at.x + size.x, at.y + size.y);
        drawing->AddRectFilled(at, end, colours.fill, size.y / 2.0f);
        drawing->AddRect(at, end, colours.border, size.y / 2.0f);
        drawing->AddText(ImVec2(at.x + padding.x, at.y + padding.y), colours.text, text);
        return clicked;
    }

    void muted(char const* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::MUTED);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    void note(char const* text)
    {
        ImGui::PushTextWrapPos(0.0f);
        muted(text);
        ImGui::PopTextWrapPos();
    }

    void heading(char const* text)
    {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
        ImGui::TextUnformatted(text);
        ImGui::PopFont();
    }

    void big(char const* text, ImU32 colour)
    {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    void page_header(char const* title, char const* lead)
    {
        heading(title);
        note(lead);
        ImGui::Separator();
    }

    void section(char const* title, char const* aside)
    {
        ImGui::Spacing();
        ImGui::TextUnformatted(title);
        if (aside != nullptr)
        {
            ImGui::SameLine();
            muted(aside);
        }
        ImGui::Spacing();
    }

    void row(char const* label, bool off)
    {
        ImU32 shade = colour::MUTED;
        if (off)
        {
            shade = colour::DIM;
        }
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, shade);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();

        constexpr float MIN_CONTROL_WIDTH = 90.0f;
        float label_end = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetStyle().ItemSpacing.x;
        float control_x = std::max(scaled(LABEL_WIDTH), label_end);
        float available = ImGui::GetWindowContentRegionMax().x - control_x;
        if (available >= scaled(MIN_CONTROL_WIDTH))
        {
            ImGui::SameLine(control_x);
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
    }

    void end_row(char const* technical_name)
    {
        if (technical_name != nullptr)
        {
            ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.9f);
            ImGui::PushStyleColor(ImGuiCol_Text, colour::DIM);
            ImGui::TextUnformatted(technical_name);
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }
    }

    void begin_box(Tone tone, bool full_width)
    {
        IM_ASSERT(not box_.open);
        box_.open = true;
        box_.tone = tone;
        box_.full_width = full_width;
        box_.splitter.Split(ImGui::GetWindowDrawList(), 2);
        box_.splitter.SetCurrentChannel(ImGui::GetWindowDrawList(), 1);
        float const padding = scaled(8.0f);
        box_.right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0.0f, padding - ImGui::GetStyle().ItemSpacing.y));
        ImGui::Indent(padding);
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + ImGui::GetContentRegionAvail().x - 2.0f * padding);
        ImGui::PushStyleColor(ImGuiCol_Text, tone_colours(tone).text);
    }

    void end_box()
    {
        IM_ASSERT(box_.open);
        float const padding = scaled(8.0f);
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::Unindent(padding);
        ImGui::Dummy(ImVec2(0.0f, padding - ImGui::GetStyle().ItemSpacing.y));
        ImGui::EndGroup();
        ImDrawList* drawing = ImGui::GetWindowDrawList();
        ImVec2 const min = ImGui::GetItemRectMin();
        ImVec2 max(box_.right, ImGui::GetItemRectMax().y);
        if (not box_.full_width)
        {
            max.x = ImGui::GetItemRectMax().x + padding;
        }
        Colours const colours = tone_colours(box_.tone);
        box_.splitter.SetCurrentChannel(drawing, 0);
        drawing->AddRectFilled(min, max, colours.fill, scaled(6.0f));
        drawing->AddRect(min, max, colours.border, scaled(6.0f));
        box_.splitter.Merge(drawing);
        box_.open = false;
    }

    void info(char const* text)
    {
        begin_box(Tone::busy);
        ImGui::TextUnformatted(text);
        end_box();
    }

    bool segment(char const* label, bool selected, char const* tooltip, char const* reason)
    {
        if (selected)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, colour::ACCENT2);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour::ACCENT2);
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, colour::PANEL);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour::PANEL3);
            ImGui::PushStyleColor(ImGuiCol_Text, colour::MUTED);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(scaled(9.0f), scaled(3.0f)));
        ImGui::BeginDisabled(reason != nullptr);
        bool const clicked = ImGui::Button(label);
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        if (reason != nullptr)
        {
            ImGui::SetItemTooltip("%s", reason);
        }
        else if (tooltip != nullptr)
        {
            ImGui::SetItemTooltip("%s", tooltip);
        }
        return clicked and reason == nullptr;
    }
}

#include <algorithm>
#include <cmath>

#include "envelope.h"
#include "overview.h"
#include "theme.h"

namespace rtm
{
    namespace
    {
        constexpr float PIXELS_PER_COLUMN = 2.0f;
        constexpr float EDGE_TOLERANCE = 5.0f;
        constexpr float SWEEP_THRESHOLD = 3.0f;
        constexpr float RUG_HEIGHT = 3.0f;
    }

    bool Overview::Key::operator==(Key const& other) const
    {
        return columns == other.columns
            and kind == other.kind
            and factor == other.factor
            and visible == other.visible;
    }

    void Overview::rebuild(Workspace const& workspace, Key const& key)
    {
        key_ = key;
        built_ = true;

        bool any = false;
        for (std::size_t index : workspace.rows())
        {
            double first;
            double last;
            if (not time_span(*workspace.serie(index, Kind::PERIOD), first, last))
            {
                continue;
            }
            if (not any)
            {
                run_min_ = first;
                run_max_ = last;
                any = true;
            }
            run_min_ = std::min(run_min_, first);
            run_max_ = std::max(run_max_, last);
        }
        if (not any or run_max_ <= run_min_)
        {
            run_min_ = 0;
            run_max_ = 1;
        }

        maxima_.assign(key.columns, 0.0);
        late_.assign(key.columns, false);
        for (std::size_t index : workspace.rows())
        {
            if (index >= key.visible.size() or not key.visible[index])
            {
                continue;
            }
            Serie const& serie = *workspace.serie(index, key.kind);
            std::vector<EnvelopeColumn> envelope = max_envelope(serie, run_min_, run_max_, key.columns);
            for (std::size_t c = 0; c < envelope.size(); ++c)
            {
                if (not envelope[c].valid)
                {
                    continue;
                }
                Point const& worst = envelope[c].worst;
                maxima_[c] = std::max(maxima_[c], worst.y);
                double period = serie.period_at(worst.x);
                if (period > 0 and worst.y > period * key.factor)
                {
                    late_[c] = true;
                }
            }
        }

        y_low_ = 0;
        y_high_ = 0;
        bool has_value = false;
        for (double value : maxima_)
        {
            if (value <= 0)
            {
                continue;
            }
            if (not has_value)
            {
                y_low_ = value;
                y_high_ = value;
                has_value = true;
            }
            y_low_ = std::min(y_low_, value);
            y_high_ = std::max(y_high_, value);
        }
    }

    void Overview::draw(Workspace& workspace, float height)
    {
        float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        height = std::max(1.0f, height);

        Key key;
        key.columns = std::max<std::size_t>(1, static_cast<std::size_t>(width / ui::scaled(PIXELS_PER_COLUMN)));
        key.kind = workspace.primary_kind();
        key.factor = workspace.plot(key.kind).deadline_factor();
        key.visible.assign(workspace.size(), false);
        for (std::size_t index : workspace.rows())
        {
            key.visible[index] = workspace.visible(index);
        }
        if (not built_ or not (key == key_))
        {
            rebuild(workspace, key);
        }

        ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##overview", ImVec2(width, height));
        bool hovered = ImGui::IsItemHovered();
        ImVec2 corner(origin.x + width, origin.y + height);

        double span = run_max_ - run_min_;
        auto to_px = [&](double x)
        {
            return origin.x + static_cast<float>((x - run_min_) / span) * width;
        };
        auto to_x = [&](float px)
        {
            return run_min_ + static_cast<double>((px - origin.x) / width) * span;
        };

        ImDrawList* drawing = ImGui::GetWindowDrawList();
        drawing->AddRectFilled(origin, corner, ui::colour::VIEW);

        float bottom = corner.y - ui::scaled(RUG_HEIGHT) - 1.0f;
        float usable = std::max(1.0f, bottom - origin.y - 2.0f);
        double log_low = std::log10(std::max(y_low_, 1e-9));
        double log_span = std::log10(std::max(y_high_, 1e-9)) - log_low;
        float column_px = width / static_cast<float>(maxima_.size());
        for (std::size_t c = 0; c < maxima_.size(); ++c)
        {
            float x = origin.x + (static_cast<float>(c) + 0.5f) * column_px;
            if (maxima_[c] > 0)
            {
                float fraction = 1.0f;
                if (log_span > 0)
                {
                    fraction = static_cast<float>((std::log10(maxima_[c]) - log_low) / log_span);
                }
                float top = bottom - std::max(1.0f, fraction * usable);
                drawing->AddLine(ImVec2(x, bottom), ImVec2(x, top), ui::colour::DIM, column_px);
            }
            if (late_[c])
            {
                drawing->AddRectFilled(ImVec2(x - column_px * 0.5f, corner.y - ui::scaled(RUG_HEIGHT)),
                                       ImVec2(x + column_px * 0.5f, corner.y), ui::colour::BAD);
            }
        }

        float box_left = std::clamp(to_px(workspace.x_min), origin.x, corner.x);
        float box_right = std::clamp(to_px(workspace.x_max), origin.x, corner.x);
        box_right = std::max(box_right, box_left + 1.0f);
        drawing->AddRectFilled(ImVec2(box_left, origin.y), ImVec2(box_right, corner.y),
                               (ui::colour::ACCENT & 0x00FFFFFFu) | 0x30000000u);
        drawing->AddRect(ImVec2(box_left, origin.y), ImVec2(box_right, corner.y), ui::colour::ACCENT);
        drawing->AddRect(origin, corner, ui::colour::LINE);

        float mouse = ImGui::GetIO().MousePos.x;
        float tolerance = ui::scaled(EDGE_TOLERANCE);
        bool on_edge = std::abs(mouse - box_left) < tolerance or std::abs(mouse - box_right) < tolerance;
        if (hovered or ImGui::IsItemActive())
        {
            bool narrow_box = box_right - box_left < 2.0f * tolerance;
            if ((on_edge and not narrow_box) or drag_ == Drag::LEFT or drag_ == Drag::RIGHT)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
            else if ((mouse > box_left and mouse < box_right) or drag_ == Drag::PAN)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }

        if (hovered and ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            workspace.zoom_x(run_min_, run_max_);
            drag_ = Drag::NONE;
            return;
        }

        if (ImGui::IsItemActivated())
        {
            press_x_ = to_x(mouse);
            press_min_ = workspace.x_min;
            press_max_ = workspace.x_max;
            bool narrow = box_right - box_left < 2.0f * tolerance;
            if (narrow and mouse > box_left - tolerance and mouse < box_right + tolerance)
            {
                drag_ = Drag::PAN;
            }
            else if (std::abs(mouse - box_left) < tolerance)
            {
                drag_ = Drag::LEFT;
            }
            else if (std::abs(mouse - box_right) < tolerance)
            {
                drag_ = Drag::RIGHT;
            }
            else if (mouse > box_left and mouse < box_right)
            {
                drag_ = Drag::PAN;
            }
            else
            {
                drag_ = Drag::SWEEP;
            }
        }

        if (ImGui::IsItemActive())
        {
            double x = to_x(mouse);
            double minimum_width = span * 1e-6;
            if (drag_ == Drag::PAN)
            {
                double delta = x - press_x_;
                workspace.zoom_x(press_min_ + delta, press_max_ + delta);
            }
            else if (drag_ == Drag::LEFT)
            {
                workspace.zoom_x(std::min(x, workspace.x_max - minimum_width), workspace.x_max);
            }
            else if (drag_ == Drag::RIGHT)
            {
                workspace.zoom_x(workspace.x_min, std::max(x, workspace.x_min + minimum_width));
            }
            else if (drag_ == Drag::SWEEP and std::abs(mouse - to_px(press_x_)) > ui::scaled(SWEEP_THRESHOLD))
            {
                workspace.zoom_x(std::min(press_x_, x), std::max(press_x_, x));
            }
        }
        if (ImGui::IsItemDeactivated())
        {
            drag_ = Drag::NONE;
        }

        if (hovered and drag_ == Drag::NONE)
        {
            ImGui::SetItemTooltip("Whole run, largest sample per column, deadline misses in red. "
                                  "Drag the box to pan, its edges to resize, elsewhere to select a window. "
                                  "Double-click shows the whole run.");
        }
    }
}

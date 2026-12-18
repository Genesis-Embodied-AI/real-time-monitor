#include <algorithm>
#include <imgui.h>

#include "workspace.h"

namespace rtm
{
    char const* kind_name(Kind kind)
    {
        if (kind == Kind::BUSY)
        {
            return "Busy";
        }
        return "Period";
    }

    Workspace::Workspace(Editor& editor, Plot& diff, Plot& up, Log& log)
        : editor_{editor}
        , log_{log}
        , diff_{diff}
        , up_{up}
    {
    }

    void Workspace::refresh()
    {
        if (rows_built_for_ == size())
        {
            return;
        }
        rows_ = editor_.rows();
        rows_built_for_ = size();
    }

    Plot& Workspace::plot(Kind kind)
    {
        if (kind == Kind::BUSY)
        {
            return up_;
        }
        return diff_;
    }

    Plot const& Workspace::plot(Kind kind) const
    {
        if (kind == Kind::BUSY)
        {
            return up_;
        }
        return diff_;
    }

    std::shared_ptr<Serie> const& Workspace::serie(std::size_t index, Kind kind) const
    {
        CurveInfo const& curve = curves()[index];
        if (kind == Kind::BUSY)
        {
            return curve.up;
        }
        return curve.diff;
    }

    bool Workspace::visible(std::size_t index) const
    {
        return diff_.is_visible(curves()[index].diff.get());
    }

    void Workspace::set_visible(std::size_t index, bool visible)
    {
        CurveInfo const& curve = curves()[index];
        diff_.set_visible(curve.diff.get(), visible);
        up_.set_visible(curve.up.get(), visible);
    }

    std::size_t Workspace::visible_count() const
    {
        std::size_t count = 0;
        for (std::size_t i : rows_)
        {
            if (visible(i))
            {
                ++count;
            }
        }
        return count;
    }

    int Workspace::index_of(Serie const* serie) const
    {
        auto const& all = curves();
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].diff.get() == serie or all[i].up.get() == serie)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool Workspace::has_focus() const
    {
        return focused >= 0 and static_cast<std::size_t>(focused) < size();
    }

    CurveInfo* Workspace::focused_curve()
    {
        if (not has_focus())
        {
            return nullptr;
        }
        return &curves()[static_cast<std::size_t>(focused)];
    }

    void Workspace::focus(int index)
    {
        if (index != focused)
        {
            focused = index;
            focus_moved = true;
        }
    }

    Kind Workspace::primary_kind() const
    {
        if (view == View::BUSY)
        {
            return Kind::BUSY;
        }
        return Kind::PERIOD;
    }

    bool Workspace::shows(Kind kind) const
    {
        if (view == View::BOTH)
        {
            return true;
        }
        return primary_kind() == kind;
    }

    bool Workspace::Snapshot::operator==(Snapshot const& other) const
    {
        return x_min == other.x_min and x_max == other.x_max and view == other.view and focused == other.focused;
    }

    Workspace::Snapshot Workspace::snapshot() const
    {
        return Snapshot{x_min, x_max, view, focused};
    }

    void Workspace::track_history()
    {
        constexpr double SETTLE_SECONDS = 0.15;
        constexpr std::size_t MAX_HISTORY = 100;

        Snapshot now = snapshot();
        double time = ImGui::GetTime();
        if (restoring_ or not committed_valid_)
        {
            committed_ = now;
            committed_valid_ = range_ready_;
            candidate_ = now;
            restoring_ = false;
            return;
        }
        if (now == committed_)
        {
            candidate_ = now;
            return;
        }
        if (not (now == candidate_))
        {
            candidate_ = now;
            candidate_since_ = time;
            return;
        }
        bool busy = ImGui::IsMouseDown(ImGuiMouseButton_Left) or ImGui::GetIO().MouseWheel != 0.0f;
        if (busy or time - candidate_since_ < SETTLE_SECONDS)
        {
            return;
        }
        history_.push_back(committed_);
        if (history_.size() > MAX_HISTORY)
        {
            history_.erase(history_.begin());
        }
        committed_ = now;
    }

    void Workspace::go_back()
    {
        if (history_.empty())
        {
            return;
        }
        Snapshot previous = history_.back();
        history_.pop_back();
        zoom_x(previous.x_min, previous.x_max);
        view = previous.view;
        page = Page::ANALYZE;
        if (previous.focused >= 0 and static_cast<std::size_t>(previous.focused) < size())
        {
            focus(previous.focused);
        }
        restoring_ = true;
    }

    void Workspace::set_log_y(bool log)
    {
        for (Kind kind : {Kind::PERIOD, Kind::BUSY})
        {
            if (shows(kind))
            {
                log_y_[static_cast<std::size_t>(kind)] = log;
            }
        }
    }

    void Workspace::fit_x()
    {
        double x_lo = 0;
        double x_hi = 0;
        bool found = false;
        for (Plot const* p : {&diff_, &up_})
        {
            double p_x_min;
            double p_x_max;
            double p_y_min;
            double p_y_max;
            if (not p->compute_visible_limits(p_x_min, p_x_max, p_y_min, p_y_max))
            {
                continue;
            }
            if (not found)
            {
                x_lo = p_x_min;
                x_hi = p_x_max;
                found = true;
            }
            x_lo = std::min(x_lo, p_x_min);
            x_hi = std::max(x_hi, p_x_max);
        }

        if (found and x_lo < x_hi)
        {
            zoom_x(x_lo, x_hi);
        }
    }

    void Workspace::zoom_on(Kind kind, Point point, double period)
    {
        constexpr double ZOOM_PERIODS = 50.0;
        constexpr double ZOOM_FALLBACK_S = 0.05;
        constexpr double ZOOM_Y_MARGIN = 1.15;

        if (not shows(kind))
        {
            if (kind == Kind::BUSY)
            {
                view = View::BUSY;
            }
            else
            {
                view = View::PERIOD;
            }
        }
        page = Page::ANALYZE;

        double half_width = ZOOM_FALLBACK_S;
        if (period > 0)
        {
            half_width = ZOOM_PERIODS * period * 1e-3;
        }
        zoom_x(point.x - half_width, point.x + half_width);
        double y = point.y;
        if (relative and period > 0)
        {
            y = point.y / period;
        }
        if (y > 0)
        {
            plot(kind).zoom_y(0, y * ZOOM_Y_MARGIN);
        }
    }

    void Workspace::zoom_x(double new_min, double new_max)
    {
        x_min = new_min;
        x_max = new_max;
        range_ready_ = true;
    }
}

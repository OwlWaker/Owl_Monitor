#include <algorithm>
#include <cstdio>
#include <exception>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <vk_window_lib/application.hpp>

#include "view.hpp"

namespace
{
using namespace vk_window_lib;
using namespace calculator;

class Demo
{
  public:
    explicit Demo(Size size) : size_(size), view_(size_, page_, PanePreference(), dark_, calculator_, history_) {}

    void HandleEvent(const WindowEvent& event)
    {
        switch (event.type)
        {
        case WindowEventType::PointerMove: UpdatePointer(event.position); break;

        case WindowEventType::MousePress:

            if (event.button == MouseButton::Left)
            {
                UpdatePointer(event.position);
                SetControlState(pressed_, hovered_);
                SetControlState(focused_, {});
            }
            break;

        case WindowEventType::MouseRelease:

            if (event.button == MouseButton::Left)
            {
                UpdatePointer(event.position);
                const Action pressed = pressed_;
                SetControlState(pressed_, {});

                if (pressed == hovered_) Activate(pressed);
            }
            break;

        case WindowEventType::PointerLeave:

            pointer_.reset();
            SetControlState(hovered_, {});
            SetControlState(pressed_, {});
            break;

        case WindowEventType::FocusLost:

            SetControlState(pressed_, {});
            SetControlState(focused_, {});
            break;

        case WindowEventType::KeyPress: HandleKey(event); break;

        case WindowEventType::TextInput:

            if (page_ == Page::Calculator && event.codepoint < 128)
            {
                const char command = static_cast<char>(event.codepoint);

                if (std::string_view("0123456789.+-*/=").find(command) != std::string_view::npos)
                {
                    SetControlState(focused_, {});
                    Compute(command);
                }
            }
            break;

        case WindowEventType::Resized: Resize(event.size); break;
        case WindowEventType::FramebufferResized:
        case WindowEventType::ContentScaleChanged:
        case WindowEventType::Refresh:
        case WindowEventType::Restored:
        case WindowEventType::Maximized:
        case WindowEventType::Unmaximized: InvalidateAll(); break;

        default: break;
        }
    }

    bool NeedsRedraw() const
    {
        return redraw_all_ || damage_.has_value();
    }

    void Draw(Window& window)
    {
        if (!NeedsRedraw()) return;

        view_.PrepareText(window);
        const Color background = view_.GetBackdrop();

        // Combine this round's event changes and present once. Fall back to a full frame when the previous canvas is invalid.
        if (damage_ && !window.RedrawRegion(*damage_, background)) InvalidateAll();

        if (redraw_all_ && !window.Redraw(background)) return;

        view_.Draw(window, hovered_, pressed_, focused_, damage_);
        window.Present();
        redraw_all_ = window.NeedsPresentationRetry();
        damage_.reset();
    }

  private:
    void InvalidateAll()
    {
        redraw_all_ = true;
        damage_.reset();
    }

    void Invalidate(Rect bounds)
    {
        if (redraw_all_ || bounds.w <= 0 || bounds.h <= 0) return;

        bounds = OutsetForAntialiasing(bounds);
        if (damage_)
        {
            const float left = std::min(bounds.x, damage_->x);
            const float top = std::min(bounds.y, damage_->y);
            bounds = {left, top, std::max(bounds.GetRight(), damage_->GetRight()) - left, std::max(bounds.GetBottom(), damage_->GetBottom()) - top};
        }
        damage_ = bounds;
    }

    void InvalidateControl(Action action)
    {
        if (redraw_all_ || action == Action{}) return;

        const auto& controls = view_.GetControls();
        const auto control = std::ranges::find(controls, action, &View::Control::action);

        if (control != controls.end()) Invalidate(control->button.bounds);
    }

    void SetControlState(Action& current, Action next)
    {
        if (current == next) return;

        InvalidateControl(current);
        InvalidateControl(next);
        current = next;
    }

    void Resize(Size size)
    {
        if (size.width <= 0 || size.height <= 0 || (size.width == size_.width && size.height == size_.height)) return;

        size_ = size;
        pressed_ = {};
        InvalidateAll();
        RebuildView();
    }

    bool& PanePreference()
    {
        if (size_.width >= kExpandedPaneWidth) return wide_pane_open_;

        return narrow_pane_open_;
    }

    void UpdatePointer(Point point)
    {
        pointer_ = point;
        SetControlState(hovered_, view_.HitTest(point));
    }

    void RebuildView()
    {
        view_ = View(size_, page_, PanePreference(), dark_, calculator_, history_);
        const auto& controls = view_.GetControls();
        if (std::ranges::none_of(controls, [&](const View::Control& control) { return control.action == focused_; })) focused_ = {};

        if (pointer_) UpdatePointer(*pointer_);
    }

    void MoveFocus(bool backward)
    {
        const auto& controls = view_.GetControls();
        const auto current = std::ranges::find(controls, focused_, &View::Control::action);

        if (backward)
        {
            auto next = controls.end();

            if (current != controls.begin() && current != controls.end()) next = current;

            SetControlState(focused_, std::prev(next)->action);
        }
        else
        {
            auto next = controls.begin();

            if (current != controls.end() && std::next(current) != controls.end()) next = std::next(current);

            SetControlState(focused_, next->action);
        }
    }

    void HandleKey(const WindowEvent& event)
    {
        if (event.modifiers.super || event.modifiers.control || event.modifiers.alt) return;

        if (event.key == Key::Tab)
        {
            if (!event.repeat) MoveFocus(event.modifiers.shift);

            return;
        }

        if ((event.key == Key::Enter || event.key == Key::Space) && focused_ != Action{})
        {
            if (!event.repeat) Activate(focused_);

            return;
        }

        if (page_ != Page::Calculator) return;

        switch (event.key)
        {
        case Key::Escape: Compute('C'); break;
        case Key::Backspace: Compute('\b'); break;
        case Key::Enter:
            if (!event.repeat) Compute('=');
            break;
        default: break;
        }
    }

    void Compute(char command)
    {
        const Calculator previous = calculator_;
        auto result = calculator_.Press(command);
        const bool display_changed = previous.Display() != calculator_.Display() || previous.Expression() != calculator_.Expression() ||
                                     previous.HasError() != calculator_.HasError();

        if (!display_changed && !result) return;

        if (display_changed) Invalidate(view_.GetCalculatorDisplayBounds());

        for (const auto& control : view_.GetControls())
        {
            if (control.action.command != Command::Key) continue;

            const char key = kKeys[control.action.index].command;

            if (previous.IsPending(key) != calculator_.IsPending(key)) Invalidate(control.button.bounds);
        }

        if (result)
        {
            SetControlState(pressed_, {});
            Invalidate(view_.GetRecentResultsBounds());

            if (history_.size() == kHistoryLimit) history_.pop_back();

            history_.insert(history_.begin(), std::move(*result));
        }

        // Rebuild so the page layout stays consistent when the expression, key selection state, or recent results change.
        RebuildView();
    }

    void Activate(Action action)
    {
        switch (action.command)
        {
        case Command::None: return;
        case Command::TogglePane: PanePreference() = !PanePreference(); break;
        case Command::Calculator: page_ = Page::Calculator; break;
        case Command::History:
        case Command::OpenHistory: page_ = Page::History; break;
        case Command::Settings: page_ = Page::Settings; break;
        case Command::ClearHistory: history_.clear(); break;
        case Command::Light: dark_ = false; break;
        case Command::Dark: dark_ = true; break;

        case Command::Key: Compute(kKeys[action.index].command); return;

        case Command::Result:

            calculator_.Restore(history_[action.index].value);
            page_ = Page::Calculator;
            focused_ = {};
            break;
        }

        InvalidateAll();
        RebuildView();
    }

    Size size_;
    Page page_ = Page::Calculator;
    bool wide_pane_open_ = true;
    bool narrow_pane_open_ = false;
    bool dark_ = false;
    Calculator calculator_;
    std::vector<Result> history_;
    View view_;
    std::optional<Point> pointer_;
    Action hovered_;
    Action pressed_;
    Action focused_;
    std::optional<Rect> damage_;
    bool redraw_all_ = true;
};
}

int main()
{
    using namespace vk_window_lib;

    try
    {
        Application application;
        const WindowOptions options{.width = 1040,
                                    .height = 678,
                                    .title = "Sum Studio",
                                    .size_limits = {.min_width = 610, .min_height = 580},
                                    .titlebar_region = {80, 0, 960, kTitlebarHeight},
                                    .backdrop = {.material = BackdropMaterial::Glass},
                                    .font = {.font_config = {.max_size_caches = 12}}};

        Demo demo({static_cast<float>(options.width), static_cast<float>(options.height)});
        Window window(options);

        // AppKit's live resize loop never returns to the main loop; redraw synchronously in the native size callback.
        window.SetLiveResizeCallback([&] {
            const Size size = window.GetSize();
            if (size.width <= 0 || size.height <= 0) return;

            window.SetTitlebarRegion({80, 0, size.width - 80, kTitlebarHeight});
            demo.HandleEvent({.type = WindowEventType::Resized, .size = size});

            if (window.IsPresentable()) demo.Draw(window);
        });

        bool running = true;

        constexpr double kRetryDelay = 1.0 / 60.0;
        while (running && application.PollEvents())
        {
            WindowEvent event;
            while (window.PollEvent(event))
            {
                if (event.type == WindowEventType::CloseRequested)
                {
                    running = false;
                    break;
                }

                if (event.type == WindowEventType::Resized) window.SetTitlebarRegion({80, 0, event.size.width - 80, kTitlebarHeight});

                demo.HandleEvent(event);
            }
            if (!running) break;

            if (!demo.NeedsRedraw() || !window.IsPresentable())
            {
                application.WaitEvents();
                continue;
            }

            demo.Draw(window);

            if (demo.NeedsRedraw()) application.WaitEvents(kRetryDelay);
        }
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ERROR] %s\n", error.what());
        return 1;
    }
}

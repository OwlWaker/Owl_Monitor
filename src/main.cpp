#include <algorithm>
#include <cstdio>
#include <exception>
#include <optional>

#include <vk_window_lib/application.hpp>

#include "owl_monitor.hpp"

int main()
{
    using namespace vk_window_lib;

    try
    {
        Application application;
        Window window(CreateWindowOptions());
        TaskManager task_manager(window);

        const auto draw = [&](UiFrame ui) {
            try
            {
                task_manager.DrawFrame(ui);
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "[ERROR] Frame failed: %s\n", error.what());
            }
        };

        task_manager.Resize(window.GetSize());
        window.SetLiveResizeCallback([&] {
            task_manager.Resize(window.GetSize());
            const Point mouse = window.GetMousePosition();
            draw({mouse.x, mouse.y});
        });

        window.Show();

        bool need_redraw = true;
        double last = Application::Now();
        while (application.PollEvents())
        {
            input::InputState input;
            std::optional<Point> click;
            bool close_requested = false;
            WindowEvent event;
            while (window.PollEvent(event))
            {
                if (event.type == WindowEventType::CloseRequested)
                {
                    close_requested = true;
                    break;
                }

                input.OnEvent(event);
                switch (event.type)
                {
                case WindowEventType::MousePress:

                    if (event.button == MouseButton::Left) click = event.position;

                    break;

                case WindowEventType::FocusLost: click.reset(); break;

                case WindowEventType::Resized:

                    need_redraw |= task_manager.Resize(event.size);
                    break;

                case WindowEventType::PointerMove:
                case WindowEventType::PointerEnter:
                case WindowEventType::PointerLeave:
                case WindowEventType::Refresh:
                case WindowEventType::FramebufferResized:
                case WindowEventType::Restored:
                case WindowEventType::Unmaximized: need_redraw = true; break;
                default: break;
                }
            }

            if (close_requested) break;

            const double now = Application::Now();
            const float dt = static_cast<float>(std::min(now - last, 0.1));
            last = now;

            need_redraw |= task_manager.Update(input.ScrollDelta(), input.Keys(), dt);
            need_redraw |= click.has_value();

            if (need_redraw)
            {
                Point mouse;
                if (click) mouse = *click;

                else mouse = window.GetMousePosition();

                draw({mouse.x, mouse.y, click.has_value()});
                need_redraw = window.NeedsPresentationRetry();
                if (need_redraw) application.WaitEvents(0.016);
            }
            else
            {
                application.WaitEvents(0.02);
            }
        }
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ERROR] Startup failed: %s\n", error.what());
        return 1;
    }
}

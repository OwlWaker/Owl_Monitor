#include <algorithm>
#include <cstdio>
#include <exception>

#include <vk_window_lib/application.hpp>
#include "owl_monitor.hpp"

int main()
{
    try
    {
        vk_window_lib::Application application;
        vk_window_lib::Window window(CreateWindowOptions());
        TaskManager task_manager(window);

        task_manager.Resize(window.GetSize());
        window.SetLiveResizeCallback([&] {
            task_manager.Resize(window.GetSize());
            task_manager.RequestFullRedraw();
            task_manager.DrawFrame();
        });

        window.Show();
        task_manager.HandleEvent({.type = vk_window_lib::WindowEventType::PointerEnter});

        constexpr double kPresentationRetryDelay = 1.0 / 60.0;
        while (application.PollEvents())
        {
            vk_window_lib::WindowEvent event;
            while (window.PollEvent(event))
            {
                if (event.type == vk_window_lib::WindowEventType::CloseRequested) return 0;

                task_manager.HandleEvent(event);
            }

            task_manager.Update(vk_window_lib::Application::Now());
            const bool presented = task_manager.DrawFrame();
            double wait = task_manager.NextDeadline() - vk_window_lib::Application::Now();

            if (!presented && window.IsPresentable()) wait = std::min(wait, kPresentationRetryDelay);

            if (wait > 0.0) application.WaitEvents(wait);
        }
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ERROR] Application failed: %s\n", error.what());
        return 1;
    }
}

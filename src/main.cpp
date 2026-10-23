// 程序入口与主循环。
// Program entry point and main loop.
#include "owl_monitor.hpp"
#include "system.hpp"
#include "visual_ui.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>

namespace
{
// 窗口标题（跟随系统语言）
// Window title (follows the system language)
const char* WindowTitle()
{
    return sys::Tr("猫头鹰监看器", "Owl Monitor");
}
} // namespace

// 应用主循环：创建窗口 → 建 visual_ui 上下文与渲染前端 → 进入事件循环。
// 所有资源都是 RAII：窗口、context、renderer 与 TaskManager 在作用域结束时按声明逆序释放。
// Application main loop. Every resource is RAII: the window, context, renderer and task
// manager are released in reverse declaration order when the scope ends.
int main()
{
    try
    {
        platform::Window window(WindowTitle());

        // 句柄交给 visual_ui：挂上 CAMetalLayer、建出 VkSurface、交换链与五条管线
        // Hand the NSWindow to visual_ui: it attaches the layer and builds the swapchain
        auto context = std::make_unique<vu::VulkanContext>(window.NativeHandle());
        // 构造即建好字体；失败时抛 vu::Error
        // Construction builds the font; it throws vu::Error on failure
        auto renderer = std::make_unique<Renderer>(*context);

        input::InputState input;
        input.Attach(window.Get());

        TaskManager task_manager(window);
        int width = 0;
        int height = 0;
        window.GetSize(width, height);
        int framebuffer_width = 0;
        int framebuffer_height = 0;
        window.GetFramebufferSize(framebuffer_width, framebuffer_height);
        task_manager.Resize((float)width, (float)height);

        // 画一帧：把帧缓冲像素尺寸交给 visual_ui，再以窗口点尺寸开始一帧。
        // Render one frame: hand the framebuffer size to visual_ui and begin in points.
        auto draw_frame = [&]() {
            window.GetFramebufferSize(framebuffer_width, framebuffer_height);
            if (framebuffer_width <= 0 || framebuffer_height <= 0 || width <= 0 || height <= 0)
                return;
            context->SetDrawableSize(framebuffer_width, framebuffer_height);
            const float scale = (float)framebuffer_width / (float)width;
            try
            {
                if (!renderer->BeginFrame(width, height, scale))
                    return;
                UiFrame ui{(float)input.MouseX(), (float)input.MouseY(), input.MousePressed()};
                task_manager.Draw(*renderer, ui);
                renderer->EndFrame();
            }
            catch (const std::exception& error)
            {
                // visual_ui 在缺字形/资源失败时会先放弃本帧；这里收尾后继续
                // visual_ui aborts the frame on failures; close it and continue
                renderer->AbortFrame();
                platform::ShowError("Frame Failed", error.what());
            }
        };

        draw_frame();
        window.Show();

        auto last = std::chrono::steady_clock::now();
        while (!window.ShouldClose())
        {
            window.PollEvents();

            // framebuffer 尺寸变化（含跨显示器时的倍率变化）也触发重排；不依赖 GLFW 回调，
            // 于是 window user pointer 只归 InputState 所有。
            // Framebuffer size changes (including a display scale change) also relayout;
            // no GLFW callback, so the window user pointer belongs to InputState alone.
            bool resized = false;
            int new_framebuffer_width = 0;
            int new_framebuffer_height = 0;
            window.GetFramebufferSize(new_framebuffer_width, new_framebuffer_height);
            if (new_framebuffer_width != framebuffer_width ||
                new_framebuffer_height != framebuffer_height)
            {
                framebuffer_width = new_framebuffer_width;
                framebuffer_height = new_framebuffer_height;
                resized = true;
            }

            input.UpdateMouseState(window.Get());

            const auto now = std::chrono::steady_clock::now();
            const float dt = (float)std::min(std::chrono::duration<double>(now - last).count(), 0.1);
            last = now;

            // 窗口尺寸也可能只改了点尺寸（跨显示器时 framebuffer 回调不一定先到）
            // The point size can change without a framebuffer callback (moving displays)
            int new_width = 0;
            int new_height = 0;
            window.GetSize(new_width, new_height);
            if (new_width != width || new_height != height)
            {
                width = new_width;
                height = new_height;
                task_manager.Resize((float)width, (float)height);
                resized = true;
            }

            const bool input_changed = resized || input.MouseMoved() || input.MousePressed() ||
                                       input.Keys().Any() || input.ScrollDelta() != 0.0;

            const bool task_manager_changed =
                task_manager.Update((float)input.MouseX(), (float)input.MouseY(), input.MouseDown(),
                                    input.MousePressed(), input.ScrollDelta(), input.Keys(), dt);
            input.ConsumeFrame();

            if (input_changed || task_manager_changed)
                draw_frame();
            else
                window.WaitEventsTimeout(0.02);
        }
    }
    catch (const std::exception& error)
    {
        platform::ShowError("Init Failed", error.what());
        return -1;
    }
    return 0;
}

// Pipeline self check: a real Vulkan device, the embedded SPIR-V handed to it and all three
// pipelines built No window and no CAMetalLayer are involved, so it never touches the desktop
#include "visual_ui.hpp"

#include <cstdio>

int main()
{
    try
    {
        // 构造即建出实例、设备与三条管线：能构造出来就说明 SPIR-V 与管线都没问题
        vu::VulkanContext ctx;
        if (!ctx.GetDevice())
        {
            fprintf(stderr, "no Vulkan device\n");
            return 1;
        }
    }
    catch (const std::exception& e)
    {
        fprintf(stderr, "VulkanContext construction failed: %s\n", e.what());
        return 1;
    }

    printf("all three pipelines built\n");
    return 0;
}

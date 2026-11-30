#pragma once

namespace vk_window_lib
{
class GraphicsDevice;

/** @brief Simulates device loss for tests only; Vulkan device destruction is not invoked. */
void DebugMarkDeviceLost(const GraphicsDevice& device);
}

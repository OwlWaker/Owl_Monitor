#pragma once

#include <array>
#include <vector>

#include <vk_window_lib/types.hpp>

#include "draw_list.hpp"

namespace vk_window_lib
{
/** @brief Computes clipped triangle coverage per target pixel row and returns a mesh with the transform applied. */
std::vector<CoverageVertex> BuildTriangleCoverage(std::array<Point, 3> points, const Transform2D& transform, PixelSize target, PixelRegion scissor);

}

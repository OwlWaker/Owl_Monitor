#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <vector>

#include "geometry.hpp"
#include "triangle.hpp"

namespace
{
using namespace vk_window_lib;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

bool NearlyEqual(float first, float second, float tolerance = 0.001f)
{
    return std::abs(first - second) <= tolerance;
}

float CoverageArea(const std::vector<CoverageVertex>& mesh)
{
    float area = 0.0f;
    for (std::size_t index = 0; index + 2 < mesh.size(); index += 3)
    {
        const CoverageVertex& first = mesh[index];
        const CoverageVertex& second = mesh[index + 1];
        const CoverageVertex& third = mesh[index + 2];
        const float twice_area = std::abs((second.x - first.x) * (third.y - first.y) - (second.y - first.y) * (third.x - first.x));
        area += twice_area * 0.5f * first.coverage;
    }
    return area;
}

const std::array<Point, 3> kHalfTriangle{{{0.0f, 0.0f}, {8.0f, 0.0f}, {0.0f, 8.0f}}};

void TestTriangleCoverage()
{
    const auto mesh = BuildTriangleCoverage(kHalfTriangle, {}, {8, 8}, {0, 0, 8, 8});
    Require(!mesh.empty(), "A visible triangle should produce coverage geometry");
    Require(NearlyEqual(CoverageArea(mesh), 32.0f, 0.05f), "An 8x8 right triangle should cover half of its bounds");

    for (const CoverageVertex& vertex : mesh)
    {
        Require(vertex.x >= 0.0f && vertex.x <= 8.0f && vertex.y >= 0.0f && vertex.y <= 8.0f, "Coverage vertices should stay inside the scissor");
        Require(vertex.coverage >= 0.0f && vertex.coverage <= 1.0f, "Coverage should stay in the unit range");
    }
}

void TestTriangleCoverageClipsToScissor()
{
    const auto mesh = BuildTriangleCoverage(kHalfTriangle, {}, {8, 8}, {4, 0, 4, 4});
    Require(NearlyEqual(CoverageArea(mesh), 8.0f, 0.05f), "Scissoring should clip the triangle to the visible 4x4 area");

    for (const CoverageVertex& vertex : mesh)
    {
        Require(vertex.x >= 4.0f && vertex.x <= 8.0f && vertex.y >= 0.0f && vertex.y <= 4.0f, "Clipped coverage should stay inside the scissor");
    }
}

void TestTriangleCoverageAppliesTransform()
{
    const auto mesh = BuildTriangleCoverage(kHalfTriangle, Transform2D::Translation(4.0f, 4.0f), {8, 8}, {0, 0, 8, 8});
    Require(NearlyEqual(CoverageArea(mesh), 16.0f, 0.05f), "Translation should move the triangle before clipping");
}

void TestDegenerateTriangle()
{
    const std::array<Point, 3> points{{{0.0f, 0.0f}, {4.0f, 4.0f}, {8.0f, 8.0f}}};
    Require(BuildTriangleCoverage(points, {}, {8, 8}, {0, 0, 8, 8}).empty(), "A collinear triangle should produce no coverage geometry");
}

void TestTriangleCoverageRejectsInvalidTarget()
{
    bool threw = false;

    try
    {
        (void)BuildTriangleCoverage(kHalfTriangle, {}, {-1, 1}, {0, 0, 0, 0});
    }
    catch (const UsageError&)
    {
        threw = true;
    }
    Require(threw, "A negative target size should throw UsageError");
}

void TestClippedPixelRegion()
{
    const PixelRegion clipped = ToClippedPixelRegion(FramebufferRect{{-1.5f, -1.5f, 3.0f, 3.0f}}, {4, 4});
    Require(clipped.x == 0 && clipped.y == 0 && clipped.width == 2 && clipped.height == 2, "Clipping should clamp the region to the target");

    const PixelRegion left = ToClippedPixelRegion(FramebufferRect{{0.0f, 0.0f, 2.5f, 1.0f}}, {4, 4});
    const PixelRegion right = ToClippedPixelRegion(FramebufferRect{{2.5f, 0.0f, 2.5f, 1.0f}}, {4, 4});
    Require(left.x + left.width == right.x, "Adjacent regions should share the same rounded pixel edge");
}
}

int main()
{
    try
    {
        TestTriangleCoverage();
        TestTriangleCoverageClipsToScissor();
        TestTriangleCoverageAppliesTransform();
        TestDegenerateTriangle();
        TestTriangleCoverageRejectsInvalidTarget();
        TestClippedPixelRegion();
        std::printf("geometry tests passed\n");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "geometry test failed: %s\n", error.what());
        return 1;
    }
}

// OwlMonitor 的纯函数单元测试：不建窗口、不碰图形设备，只断言头文件里的值类型、
// 历史缓冲与缓动函数。与 visual_ui 的 tests/ 结构一致。
// Pure unit tests: no window and no graphics device; they only exercise the value types,
// the history buffer and the easing helpers.
#include "core.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int g_failures = 0;

#define CHECK(condition)                                                                                \
    do                                                                                                  \
    {                                                                                                   \
        if (!(condition))                                                                               \
        {                                                                                               \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            ++g_failures;                                                                               \
        }                                                                                               \
    } while (0)

#define CHECK_NEAR(actual, expected, epsilon)                                                           \
    do                                                                                                  \
    {                                                                                                   \
        const double a = (actual);                                                                      \
        const double e = (expected);                                                                    \
        if (std::fabs(a - e) > (epsilon))                                                               \
        {                                                                                               \
            std::fprintf(stderr, "FAIL %s:%d: %s = %.6f, expected %.6f\n", __FILE__, __LINE__, #actual, \
                         a, e);                                                                         \
            ++g_failures;                                                                               \
        }                                                                                               \
    } while (0)

void CheckRect()
{
    constexpr Rect rect = Rect::FromEdges(10.0f, 20.0f, 40.0f, 60.0f);
    CHECK(rect.GetLeft() == 10.0f);
    CHECK(rect.GetTop() == 20.0f);
    CHECK(rect.GetRight() == 40.0f);
    CHECK(rect.GetBottom() == 60.0f);
    CHECK(rect.GetCenterX() == 25.0f);
    CHECK(rect.GetCenterY() == 40.0f);
    CHECK(rect.Contains(10.0f, 20.0f));
    CHECK(!rect.Contains(40.0f, 60.0f));
    CHECK(rect.Translated(5.0f, -5.0f).GetTopLeft().x == 15.0f);

    constexpr Rect from_diag = Rect::FromDiagonal(Point{40.0f, 60.0f}, Point{10.0f, 20.0f});
    CHECK(from_diag.x == 10.0f && from_diag.y == 20.0f && from_diag.w == 30.0f && from_diag.h == 40.0f);
}

void CheckColor()
{
    const Color mid = ColorMix(color_black, color_white, 0.5f);
    CHECK_NEAR(mid.r, 0.5, 1e-6);
    CHECK_NEAR(mid.a, 1.0, 1e-6);
    CHECK_NEAR(ColorLighten(color_black, 0.25f).r, 0.25, 1e-6);
    CHECK_NEAR(ColorSetAlpha(color_white, 0.25f).a, 0.25, 1e-6);
}

void CheckAnim()
{
    CHECK_NEAR(ui::Clamp(5.0f, 0.0f, 3.0f), 3.0, 1e-6);
    CHECK_NEAR(ui::Clamp(-1.0f, 0.0f, 3.0f), 0.0, 1e-6);
    CHECK_NEAR(ui::Approach(0.0f, 1.0f, 100.0f, 1.0f), 1.0, 1e-3);
}

void CheckHistory()
{
    std::vector<float> history;
    for (int i = 0; i < History::kHist + 10; ++i)
        History::Push(history, (float)i);
    CHECK(history.size() == (std::size_t)History::kHist);
    CHECK_NEAR(history.back(), (float)(History::kHist + 9), 1e-6);

    std::vector<float> smooth = {10.0f};
    History::PushSmooth(smooth, 20.0f);
    CHECK_NEAR(smooth.back(), 15.0f, 1e-6);
}

} // namespace

int main()
{
    CheckRect();
    CheckColor();
    CheckAnim();
    CheckHistory();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all checks passed\n");
    return 0;
}

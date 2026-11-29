

#include <cmath>
#include <cstdio>
#include <vector>

#include "owl_monitor.hpp"

namespace
{
int g_failures = 0;

#define CHECK(condition)                                                                                                                             \
    do                                                                                                                                               \
    {                                                                                                                                                \
        if (!(condition))                                                                                                                            \
        {                                                                                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                                \
            ++g_failures;                                                                                                                            \
        }                                                                                                                                            \
    }                                                                                                                                                \
    while (0)

#define CHECK_NEAR(actual, expected, epsilon)                                                                                                        \
    do                                                                                                                                               \
    {                                                                                                                                                \
        const double a = (actual);                                                                                                                   \
        const double e = (expected);                                                                                                                 \
        if (std::fabs(a - e) > (epsilon))                                                                                                            \
        {                                                                                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s = %.6f, expected %.6f\n", __FILE__, __LINE__, #actual, a, e);                                       \
            ++g_failures;                                                                                                                            \
        }                                                                                                                                            \
    }                                                                                                                                                \
    while (0)

void CheckRect()
{
    constexpr RectF rect{10.0f, 20.0f, 30.0f, 40.0f};
    CHECK(rect.GetCenterX() == 25.0f);
    CHECK(rect.GetCenterY() == 40.0f);
    CHECK(rect.Contains(10.0f, 20.0f));
    CHECK(rect.Contains(39.9f, 59.9f));
    CHECK(!rect.Contains(40.0f, 60.0f));
}

void CheckColor()
{
    constexpr Color base = vk_window_lib::MakeColorFromHex(0x804020);
    constexpr Color translucent = vk_window_lib::WithAlpha(base, 0.25f);
    CHECK_NEAR(translucent.r, 128.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.g, 64.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.b, 32.0 / 255.0, 1e-6);
    CHECK_NEAR(translucent.a, 0.25, 1e-6);
}

void CheckHistory()
{
    std::vector<float> history;
    for (int i = 0; i < History::kHist + 10; ++i)
    {
        History::Push(history, (float)i);
    }
    CHECK(history.size() == (std::size_t)History::kHist);
    CHECK_NEAR(history.back(), (float)(History::kHist + 9), 1e-6);

    std::vector<float> smooth = {10.0f};
    History::PushSmooth(smooth, 20.0f);
    CHECK_NEAR(smooth.back(), 15.0f, 1e-6);
}

}

int main()
{
    CheckRect();
    CheckColor();
    CheckHistory();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all checks passed\n");
    return 0;
}

// Unit tests over the pure helpers and the text decoder: no window, no GPU, assertions only

#include "visual_ui_internal.hpp"

#include "test_support.hpp"

#include <cstdio>

static void TestRect()
{
    vu::Rect r{10.0f, 20.0f, 30.0f, 40.0f};
    CHECK(r.GetRight() == 40.0f);
    CHECK(r.GetBottom() == 60.0f);
    CHECK(r.GetCenterY() == 40.0f);
    CHECK(r.GetTopLeft().x == 10.0f && r.GetTopLeft().y == 20.0f);

    // Contains is a half open interval: left and top are inside, right and bottom are not
    CHECK(r.Contains(10.0f, 20.0f));
    CHECK(r.Contains(39.0f, 59.0f));
    CHECK(!r.Contains(40.0f, 20.0f));
    CHECK(!r.Contains(10.0f, 60.0f));
    CHECK(!r.Contains(9.0f, 20.0f));

    // A rect built from a size sits at the origin
    vu::Rect sized = vu::Rect::FromSize(8.0f, 4.0f);
    CHECK(sized.x == 0.0f && sized.y == 0.0f && sized.w == 8.0f && sized.h == 4.0f);
}

static void TestDefaultValues()
{
    // Default construction has to leave every member at zero, not indeterminate
    vu::Point point;
    CHECK(point.x == 0.0f && point.y == 0.0f);

    vu::Rect rect;
    CHECK(rect.x == 0.0f && rect.y == 0.0f && rect.w == 0.0f && rect.h == 0.0f);
}

static void TestClampRadii()
{
    // The four corner radii are clamped to half the short side
    float tl = 100.0f, tr = 100.0f, br = 100.0f, bl = 100.0f;
    vu::ClampRadii(20.0f, 10.0f, tl, tr, br, bl);
    CHECK(tl == 5.0f && tr == 5.0f && br == 5.0f && bl == 5.0f);

    // A radius under the cap is left as it is
    tl = 1.0f, tr = 2.0f, br = 3.0f, bl = 4.0f;
    vu::ClampRadii(40.0f, 40.0f, tl, tr, br, bl);
    CHECK(tl == 1.0f && tr == 2.0f && br == 3.0f && bl == 4.0f);
}

static void TestSnapRect()
{
    // Each edge is rounded independently; a fractional rect grows to cover the same pixels
    const vu::Rect snapped = vu::detail::SnapRect(vu::Rect{10.4f, 20.6f, 5.6f, 3.4f});
    CHECK(snapped.x == 10.0f && snapped.y == 21.0f);
    CHECK(snapped.w == 6.0f && snapped.h == 3.0f);

    // A negative size collapses to zero instead of producing a negative width
    const vu::Rect collapsed = vu::detail::SnapRect(vu::Rect{10.0f, 10.0f, -5.0f, -2.0f});
    CHECK(collapsed.w == 0.0f && collapsed.h == 0.0f);
}

static void TestFillQuadVerts()
{
    float v[12];
    vu::FillQuadVerts(v, vu::Rect{0.0f, 0.0f, 10.0f, 5.0f});
    CHECK(v[0] == 0.0f && v[1] == 0.0f);
    CHECK(v[2] == 10.0f && v[3] == 0.0f);
    CHECK(v[4] == 10.0f && v[5] == 5.0f);
    CHECK(v[6] == 0.0f && v[7] == 0.0f);
    CHECK(v[8] == 10.0f && v[9] == 5.0f);
    CHECK(v[10] == 0.0f && v[11] == 5.0f);
}

static void TestUtf8()
{
    unsigned int cp = 0;
    const char* p = nullptr;

    p = vu::detail::Utf8Decode("A", &cp);
    CHECK(cp == 'A' && *p == '\0');

    // The CJK character 中, U+4E2D
    p = vu::detail::Utf8Decode("\xE4\xB8\xAD", &cp);
    CHECK(cp == 0x4E2Du && *p == '\0');

    // 😀 U+1F600
    p = vu::detail::Utf8Decode("\xF0\x9F\x98\x80", &cp);
    CHECK(cp == 0x1F600u && *p == '\0');

    // A truncated three byte sequence: one replacement character and the pointer stops there
    p = vu::detail::Utf8Decode("\xE4\xB8", &cp);
    CHECK(cp == 0xFFFDu && *p == '\0');

    // A lone continuation byte is invalid
    p = vu::detail::Utf8Decode("\x80", &cp);
    CHECK(cp == 0xFFFDu && *p == '\0');

    // The overlong encoding "\xC0\x80" claims U+0000 and is invalid
    p = vu::detail::Utf8Decode("\xC0\x80", &cp);
    CHECK(cp == 0xFFFDu);

    // The surrogate U+D800 is invalid
    p = vu::detail::Utf8Decode("\xED\xA0\x80", &cp);
    CHECK(cp == 0xFFFDu);

    CHECK(vu::detail::IsContinuation(0x80));
    CHECK(vu::detail::IsContinuation(0xBF));
    CHECK(!vu::detail::IsContinuation(0x41));

    // Regression: on a string ending in a truncated sequence the cursor has to rest exactly on the
    // terminator instead of walking past it
    const char* s = "ab\xE4\xB8";
    const char* q = s;
    while (*q)
        q = vu::detail::Utf8Decode(q, &cp);
    CHECK(q == s + 4);
}

int main()
{
    TestRect();
    TestDefaultValues();
    TestClampRadii();
    TestSnapRect();
    TestFillQuadVerts();
    TestUtf8();

    if (g_failures)
    {
        fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}

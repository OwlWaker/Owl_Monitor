#include <cmath>
#include <cstdio>

#include "input.hpp"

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

using vk_window_lib::Key;
using vk_window_lib::KeyModifiers;
using vk_window_lib::WindowEvent;
using vk_window_lib::WindowEventType;

WindowEvent MakeEvent(WindowEventType type)
{
    WindowEvent event;
    event.type = type;
    return event;
}

void CheckScroll(input::InputState& state)
{
    WindowEvent event = MakeEvent(WindowEventType::Scroll);
    event.precise = true;
    event.scroll = {0.0f, 2.5f};
    state.OnEvent(event);
    CHECK_NEAR(state.ScrollDelta(), 2.5, 1e-9);
    state = {};
    CHECK_NEAR(state.ScrollDelta(), 0.0, 1e-9);

    event.precise = false;
    event.scroll = {0.0f, -1.0f};
    state.OnEvent(event);
    CHECK_NEAR(state.ScrollDelta(), -50.0, 1e-9);
    state = {};
}

void CheckTextAndKeys(input::InputState& state)
{
    WindowEvent text = MakeEvent(WindowEventType::TextInput);
    text.codepoint = U'猫';
    state.OnEvent(text);
    text.codepoint = U'A';
    state.OnEvent(text);
    CHECK(state.Keys().typed == "\xE7\x8C\xAB"
                                "A");
    state = {};
    CHECK(state.Keys().typed.empty());

    WindowEvent key = MakeEvent(WindowEventType::KeyPress);
    key.key = Key::Backspace;
    state.OnEvent(key);
    key.key = Key::Delete;
    state.OnEvent(key);
    key.key = Key::Left;
    state.OnEvent(key);
    key.key = Key::Right;
    state.OnEvent(key);
    key.key = Key::Escape;
    state.OnEvent(key);
    key.key = Key::Enter;
    state.OnEvent(key);
    CHECK(state.Keys().backspace == 1);
    CHECK(state.Keys().del == 1);
    CHECK(state.Keys().left == 1);
    CHECK(state.Keys().right == 1);
    CHECK(state.Keys().escape);
    CHECK(state.Keys().enter);
    CHECK(!state.Keys().home);
    CHECK(!state.Keys().end);
    state = {};

    key.key = Key::Left;
    key.modifiers.super = true;
    state.OnEvent(key);
    key.key = Key::Right;
    state.OnEvent(key);
    CHECK(state.Keys().home);
    CHECK(state.Keys().end);
    state = {};

    key.key = Key::Home;
    key.modifiers = KeyModifiers{};
    state.OnEvent(key);
    key.key = Key::End;
    state.OnEvent(key);
    CHECK(state.Keys().home);
    CHECK(state.Keys().end);
    state = {};
}
}

int main()
{
    input::InputState state;

    CHECK_NEAR(state.ScrollDelta(), 0.0, 1e-9);
    CHECK(!state.Keys().Any());

    CheckScroll(state);
    CheckTextAndKeys(state);

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d input test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("OK: input bridge\n");
    return 0;
}

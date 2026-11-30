#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <string>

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

using vk_window_lib::Key;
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
    using input::EditAction;
    WindowEvent text = MakeEvent(WindowEventType::TextInput);
    text.codepoint = U'猫';
    state.OnEvent(text);
    text.codepoint = U'A';
    state.OnEvent(text);
    CHECK(state.Keys().size() == 2);
    if (state.Keys().size() == 2)
    {
        CHECK(state.Keys()[0].action == EditAction::InsertText);
        CHECK(state.Keys()[0].text == "\xE7\x8C\xAB");
        CHECK(state.Keys()[1].action == EditAction::InsertText);
        CHECK(state.Keys()[1].text == "A");
    }
    state = {};
    CHECK(state.Keys().empty());

    const struct
    {
        Key key;
        EditAction action;
    } edits[] = {
        {Key::Backspace, EditAction::Backspace}, {Key::Delete, EditAction::Delete}, {Key::Left, EditAction::Left},
        {Key::Right, EditAction::Right},        {Key::Escape, EditAction::Escape}, {Key::Enter, EditAction::Enter},
        {Key::Home, EditAction::Home},          {Key::End, EditAction::End},
    };
    WindowEvent key = MakeEvent(WindowEventType::KeyPress);
    for (const auto& edit : edits)
    {
        key.key = edit.key;
        state.OnEvent(key);
    }
    CHECK(state.Keys().size() == std::size(edits));
    for (std::size_t index = 0; index < std::min(state.Keys().size(), std::size(edits)); ++index)
    {
        CHECK(state.Keys()[index].action == edits[index].action);
    }

    state.OnEvent(MakeEvent(WindowEventType::FocusLost));
    CHECK(state.Keys().empty());

    key.modifiers.super = true;
    key.key = Key::Left;
    state.OnEvent(key);
    key.key = Key::Right;
    state.OnEvent(key);
    CHECK(state.Keys().size() == 2);
    if (state.Keys().size() == 2)
    {
        CHECK(state.Keys()[0].action == EditAction::Home);
        CHECK(state.Keys()[1].action == EditAction::End);
    }
    state = {};
}

void CheckSearchEdits()
{
    WindowEvent typed = MakeEvent(WindowEventType::TextInput);
    typed.codepoint = U'猫';
    WindowEvent backspace = MakeEvent(WindowEventType::KeyPress);
    backspace.key = Key::Backspace;

    input::InputState state;
    std::string text = "a";
    SearchBoxState search{.focused = true, .caret = 1};
    state.OnEvent(typed);
    state.OnEvent(backspace);
    CHECK(SearchBoxApplyKeys(state.Keys(), text, search).text_changed);
    CHECK(text == "a");
    CHECK(search.caret == 1);

    state = {};
    state.OnEvent(backspace);
    state.OnEvent(typed);
    CHECK(SearchBoxApplyKeys(state.Keys(), text, search).text_changed);
    CHECK(text == "\xE7\x8C\xAB");
    CHECK(search.caret == 3);

    state = {};
    WindowEvent enter = MakeEvent(WindowEventType::KeyPress);
    enter.key = Key::Enter;
    state.OnEvent(enter);
    state.OnEvent(backspace);
    const auto edit = SearchBoxApplyKeys(state.Keys(), text, search);
    CHECK(edit.redraw);
    CHECK(!edit.text_changed);
    CHECK(!search.focused);
    CHECK(text == "\xE7\x8C\xAB");
}

}

int main()
{
    input::InputState state;

    CHECK_NEAR(state.ScrollDelta(), 0.0, 1e-9);
    CHECK(state.Keys().empty());

    CheckScroll(state);
    CheckTextAndKeys(state);
    CheckSearchEdits();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d input test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("OK: input bridge\n");
    return 0;
}

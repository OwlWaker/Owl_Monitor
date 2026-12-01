#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>

#include "owl_monitor.hpp"

static int g_failures = 0;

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

static WindowEvent MakeEvent(WindowEventType type)
{
    WindowEvent event;
    event.type = type;
    return event;
}

static void CheckScroll()
{
    WindowEvent event = MakeEvent(WindowEventType::Scroll);
    event.precise = true;
    event.scroll = {0.0f, 2.5f};
    CHECK_NEAR(ScrollDelta(event), 2.5, 1e-9);

    event.precise = false;
    event.scroll = {0.0f, -1.0f};
    CHECK_NEAR(ScrollDelta(event), -50.0, 1e-9);
    CHECK_NEAR(ScrollDelta(MakeEvent(WindowEventType::FocusLost)), 0.0, 1e-9);
}

static void CheckTextAndKeys()
{
    WindowEvent text = MakeEvent(WindowEventType::TextInput);
    text.codepoint = U'猫';
    const auto cat = GetEditEvent(text);
    CHECK(cat && cat->action == EditAction::InsertText && cat->text == "猫");
    text.codepoint = U'A';
    const auto letter = GetEditEvent(text);
    CHECK(letter && letter->action == EditAction::InsertText && letter->text == "A");
    text.codepoint = 0;
    CHECK(!GetEditEvent(text));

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
        const auto action = GetEditEvent(key);
        CHECK(action && action->action == edit.action);
    }

    CHECK(!GetEditEvent(MakeEvent(WindowEventType::FocusLost)));

    key.modifiers.super = true;
    key.key = Key::Left;
    const auto home = GetEditEvent(key);
    CHECK(home && home->action == EditAction::Home);
    key.key = Key::Right;
    const auto end = GetEditEvent(key);
    CHECK(end && end->action == EditAction::End);
}

static SearchBoxEdit ApplyEdits(std::initializer_list<EditEvent> keys, std::string& text, SearchBoxState& search)
{
    SearchBoxEdit result;
    for (const auto& key : keys)
    {
        const SearchBoxEdit edit = SearchBoxApplyKey(key, text, search, 0.0);
        result.redraw |= edit.redraw;
        result.text_changed |= edit.text_changed;
    }
    return result;
}

static void CheckSearchEdits()
{
    WindowEvent typed = MakeEvent(WindowEventType::TextInput);
    typed.codepoint = U'猫';
    WindowEvent backspace = MakeEvent(WindowEventType::KeyPress);
    backspace.key = Key::Backspace;
    WindowEvent enter = MakeEvent(WindowEventType::KeyPress);
    enter.key = Key::Enter;

    const auto insert = GetEditEvent(typed);
    const auto erase = GetEditEvent(backspace);
    const auto finish = GetEditEvent(enter);
    CHECK(insert && erase && finish);

    if (!insert || !erase || !finish) return;

    std::string text = "a";
    SearchBoxState search{.focused = true, .caret = 1};
    CHECK(ApplyEdits({*insert, *erase}, text, search).text_changed);
    CHECK(text == "a");
    CHECK(search.caret == 1);

    CHECK(ApplyEdits({*erase, *insert}, text, search).text_changed);
    CHECK(text == "猫");
    CHECK(search.caret == 3);

    const auto edit = ApplyEdits({*finish, *erase}, text, search);
    CHECK(edit.redraw);
    CHECK(!edit.text_changed);
    CHECK(!search.focused);
    CHECK(text == "猫");
}

static void CheckSearchNavigation()
{
    std::string text;
    SearchBoxState search{.focused = true, .caret = 0};

    const std::initializer_list<EditEvent> insert = {
        {EditAction::InsertText, "a"},
        {EditAction::InsertText, "\xE7\x8C\xAB"},
    };
    const SearchBoxEdit inserted = ApplyEdits(insert, text, search);
    CHECK(inserted.text_changed);
    CHECK(inserted.redraw);
    CHECK(text == "a\xE7\x8C\xAB");
    CHECK(search.caret == 4);

    // Caret movement follows UTF-8 code points, not bytes.
    CHECK(!ApplyEdits({{EditAction::Left}}, text, search).text_changed);
    CHECK(search.caret == 1);
    CHECK(ApplyEdits({{EditAction::InsertText, "b"}}, text, search).text_changed);
    CHECK(text == "ab\xE7\x8C\xAB");
    CHECK(search.caret == 2);
    ApplyEdits({{EditAction::Left}, {EditAction::Right}}, text, search);
    CHECK(search.caret == 2);
    CHECK(ApplyEdits({{EditAction::Delete}}, text, search).text_changed);
    CHECK(text == "ab");
    CHECK(search.caret == 2);
    CHECK(ApplyEdits({{EditAction::Backspace}}, text, search).text_changed);
    CHECK(text == "a");
    CHECK(search.caret == 1);

    ApplyEdits({{EditAction::Home}}, text, search);
    CHECK(search.caret == 0);
    ApplyEdits({{EditAction::End}}, text, search);
    CHECK(search.caret == 1);

    // An out-of-range caret is clamped before editing.
    search.caret = 99;
    ApplyEdits({{EditAction::Left}}, text, search);
    CHECK(search.caret == 0);

    const SearchBoxEdit escape = ApplyEdits({{EditAction::Escape}}, text, search);
    CHECK(escape.text_changed);
    CHECK(escape.redraw);
    CHECK(text.empty());
    CHECK(search.caret == 0);
    CHECK(!search.focused);

    // Unfocused boxes ignore keys and keep their text.
    text = "abc";
    search = SearchBoxState{.focused = false, .caret = 1};
    const SearchBoxEdit ignored = ApplyEdits({{EditAction::Backspace}}, text, search);
    CHECK(!ignored.redraw);
    CHECK(!ignored.text_changed);
    CHECK(text == "abc");
    CHECK(search.caret == 1);

    // Enter stops editing without changing the text.
    search = SearchBoxState{.focused = true, .caret = 3};
    const SearchBoxEdit enter = ApplyEdits({{EditAction::Enter}}, text, search);
    CHECK(enter.redraw);
    CHECK(!enter.text_changed);
    CHECK(!search.focused);
    CHECK(text == "abc");

    // A key press while the caret is blinked off requests a redraw.
    search = SearchBoxState{.focused = true, .caret = 3, .caret_on = false};
    const SearchBoxEdit blink = ApplyEdits({{EditAction::Left}}, text, search);
    CHECK(blink.redraw);
    CHECK(search.caret_on);
}

static void CheckSearchTick()
{
    SearchBoxState search;
    CHECK(!SearchBoxTick(search, 1.0f));

    search.focused = true;
    search.blink_deadline = kCaretBlinkPeriod;
    CHECK(!SearchBoxTick(search, 0.4));
    CHECK(search.caret_on);
    CHECK(SearchBoxTick(search, 0.6));
    CHECK(!search.caret_on);
    CHECK_NEAR(search.blink_deadline, 1.13, 1e-9);
    CHECK(SearchBoxTick(search, 1.2));
    CHECK(search.caret_on);
    CHECK(!SearchBoxTick(search, 1.3));

    search.focused = false;
    CHECK(!SearchBoxTick(search, 2.0));
    CHECK(search.caret_on);
}

int main()
{
    CheckScroll();
    CheckTextAndKeys();
    CheckSearchEdits();
    CheckSearchNavigation();
    CheckSearchTick();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "%d input test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("OK: input bridge\n");
    return 0;
}

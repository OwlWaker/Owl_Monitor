#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
/** @brief Hold and edge state of one input button within a single snapshot round. */
struct ButtonState
{
    /** @brief Whether the button is still held when the snapshot is published. */
    bool down = false;
    /** @brief Whether a press edge occurred since the last publish. */
    bool pressed = false;
    /** @brief Whether a release edge occurred since the last publish. */
    bool released = false;
};

/** @brief Accumulates native input and publishes snapshots that stay stable for one main-loop iteration. */
class InputState
{
  public:
    /** @brief Writes a logical key's hold state and edges into the pending snapshot. */
    void RecordKey(Key key, bool press, bool release);
    /** @brief Writes a mouse button's hold state and edges into the pending snapshot. */
    void RecordMouseButton(MouseButton button, bool press, bool release);
    /** @brief Appends a committed Unicode codepoint to the pending text. */
    void RecordText(char32_t codepoint);
    /** @brief Accumulates both axes of one native scroll event. */
    void RecordScroll(Point delta);
    /** @brief Publishes pending input, keeping hold states for the next round and clearing transient values. */
    void PublishSnapshot();
    /** @brief Clears unpublished hold and transient input, used when the window loses focus. */
    void ClearPendingInput();

    /** @brief Returns a view of the text from the latest published round; valid until the next publish. */
    std::u32string_view GetTextInput() const;
    /** @brief Returns the total two-axis scroll from the latest published round. */
    Point GetScrollDelta() const;
    /** @brief Looks up a logical key's state in the published snapshot. */
    const ButtonState& GetKeyState(Key key) const;
    /** @brief Looks up a mouse button's state in the published snapshot. */
    const ButtonState& GetMouseButtonState(MouseButton button) const;

  private:
    struct Snapshot
    {
        std::array<ButtonState, static_cast<std::size_t>(Key::Count)> keys{};
        std::array<ButtonState, static_cast<std::size_t>(MouseButton::Count)> buttons{};
        Point scroll{};
        std::u32string text;
    };

    /** @brief Updated continuously by native callbacks and published on the next poll. */
    Snapshot pending_;
    /** @brief Input published in the previous round; fixed for the duration of queries. */
    Snapshot current_;
};

}

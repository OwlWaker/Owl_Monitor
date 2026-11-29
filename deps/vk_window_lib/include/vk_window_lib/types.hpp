#pragma once
#include <cstdint>
#include <stdexcept>

namespace vk_window_lib
{

/** @brief The color's RGB uses unpremultiplied sRGB values and a is linear opacity. Value initialization yields transparent black. */
struct Color
{
    /** @brief sRGB red component, usually in [0, 1]. */
    float r;
    /** @brief sRGB green component, usually in [0, 1]. */
    float g;
    /** @brief sRGB blue component, usually in [0, 1]. */
    float b;
    /** @brief Linear opacity; zero is fully transparent. */
    float a;
};

/** @brief Constructs a Color from the given values. Normalize byte colors before calling. */
inline constexpr Color MakeColor(float r, float g, float b, float a)
{
    return {r, g, b, a};
}

/** @brief Constructs a straight sRGB color from packed 0xRRGGBB and linear opacity. */
inline constexpr Color MakeColorFromHex(std::uint32_t rgb, float alpha = 1.0f)
{
    return MakeColor(static_cast<float>((rgb >> 16) & 0xff) / 255.0f, static_cast<float>((rgb >> 8) & 0xff) / 255.0f,
                     static_cast<float>(rgb & 0xff) / 255.0f, alpha);
}

/** @brief Replaces the linear opacity while preserving the straight sRGB channels. */
inline constexpr Color WithAlpha(Color color, float alpha)
{
    color.a = alpha;
    return color;
}

/** @brief Floating-point size expressed in logical points. */
struct Size
{
    /** @brief Horizontal extent. */
    float width = 0.0f;
    /** @brief Vertical extent. */
    float height = 0.0f;
};

/** @brief Integer pixel rectangle in the destination image, with open right and bottom bounds. */
struct PixelRegion
{
    /** @brief Pixel position of the region's left bound. */
    int x = 0;
    /** @brief Pixel position of the region's top bound. */
    int y = 0;
    /** @brief Number of pixel columns covered by the region. */
    int width = 0;
    /** @brief Number of pixel rows covered by the region. */
    int height = 0;
};

/** @brief Texture creation options. */
struct TextureOptions
{
    /** @brief Generates a full mip chain for the texture and uses trilinear filtering for magnification or minification sampling. */
    bool generate_mipmaps = false;
};

/** @brief Integer size expressed in physical pixels. */
struct PixelSize
{
    /** @brief Horizontal extent. */
    int width = 0;
    /** @brief Vertical extent. */
    int height = 0;
};

/** @brief Two-dimensional point or vector. The accepting interface determines the units. */
struct Point
{
    /** @brief Constructs a point at the origin. */
    Point() = default;
    /** @brief Constructs a 2D point from the given x and y. */
    constexpr Point(float x, float y) : x(x), y(y) {}
    /** @brief Horizontal coordinate. */
    float x = 0.0f;
    /** @brief Vertical coordinate. */
    float y = 0.0f;
    /** @brief Computes the component-wise sum of two 2D vectors. */
    constexpr Point operator+(Point o) const
    {
        return {x + o.x, y + o.y};
    }
};

/** @brief Axis-aligned rectangle defined by its top-left corner and size. Negative sizes are preserved on construction. */
struct Rect
{
    /** @brief Constructs a zero-sized rectangle at the origin. */
    Rect() = default;
    /** @brief Constructs a rectangle from top-left coordinates and size. */
    constexpr Rect(float x, float y, float w, float h) : x(x), y(y), w(w), h(h) {}

    /** @brief Determines whether a point falls inside the half-open region.
     * The left and top bounds are included; the right and bottom bounds are excluded. */
    constexpr bool Contains(float px, float py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    /** @brief Returns the sum of x and w. */
    constexpr float GetRight() const
    {
        return x + w;
    }
    /** @brief Returns the sum of y and h. */
    constexpr float GetBottom() const
    {
        return y + h;
    }
    /** @brief Returns the horizontal coordinate midway between the two vertical edges. */
    constexpr float GetCenterX() const
    {
        return x + w * 0.5f;
    }
    /** @brief Returns the vertical coordinate midway between the two horizontal edges. */
    constexpr float GetCenterY() const
    {
        return y + h * 0.5f;
    }

    /** @brief Returns the top-left corner formed by x and y. */
    constexpr Point GetTopLeft() const
    {
        return {x, y};
    }

    /** @brief Constructs a rectangle with its top-left corner at the origin. */
    static constexpr Rect FromSize(float w, float h)
    {
        return {0.0f, 0.0f, w, h};
    }
    /** @brief Horizontal coordinate. */
    float x = 0.0f;
    /** @brief Vertical coordinate. */
    float y = 0.0f;
    /** @brief Horizontal span of the rectangle. */
    float w = 0.0f;
    /** @brief Vertical span of the rectangle. */
    float h = 0.0f;
};

/** @brief 2D affine transform applied to column vectors. The default value is the identity matrix. */
struct Transform2D
{
    /** @brief Linear part, first row and first column; applies to the input point's x component. */
    float m00 = 1;
    /** @brief Linear part, first row and second column; applies to the input point's y component. */
    float m01 = 0;
    /** @brief Linear part, second row and first column; applies to the input point's x component. */
    float m10 = 0;
    /** @brief Linear part, second row and second column; applies to the input point's y component. */
    float m11 = 1;
    /** @brief Horizontal translation applied after the linear transform. */
    float tx = 0;
    /** @brief Vertical translation applied after the linear transform. */
    float ty = 0;

    /** @brief Compares the matrix with the identity transform exactly, component by component. */
    bool IsIdentity() const noexcept;
    /** @brief Attempts to compute an inverse matrix representable with finite floats.
     * @param[out] inverse Inverse transform written only when the computation succeeds.
     * @return true when the inverse matrix is representable. */
    bool TryInvert(Transform2D& inverse) const noexcept;
    /** @brief Maps a point to coordinates after this affine transform.
     * @exception UsageError A component cannot be represented with a finite float. */
    Point ToTransformed(Point point) const;
    /** @brief Constructs a translation matrix with the given horizontal and vertical offsets. */
    static Transform2D Translation(float x, float y);
    /** @brief Constructs a rotation matrix.
     * @param degrees Rotation amount in degrees; positive values rotate clockwise when the Y axis points down. */
    static Transform2D Rotation(float degrees);
    /** @brief Constructs a per-axis scale matrix. Zero values make the matrix non-invertible, and negative values can produce a mirror. */
    static Transform2D Scale(float x, float y);
    /** @brief Composes transforms under the column-vector convention. For a point, other is applied first, then the current matrix. */
    Transform2D operator*(const Transform2D& other) const;
};

/** @brief Four corner radii ordered clockwise starting from the top-left corner. */
struct CornerRadii
{
    /** @brief Radius of the rectangle's top-left corner. */
    float top_left = 0.0f;
    /** @brief Radius of the rectangle's top-right corner. */
    float top_right = 0.0f;
    /** @brief Radius of the rectangle's bottom-right corner. */
    float bottom_right = 0.0f;
    /** @brief Radius of the rectangle's bottom-left corner. */
    float bottom_left = 0.0f;
};

/** @brief Library error that can be caught uniformly, covering usage, system, and resource errors. */
class Error : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/** @brief Call order, arguments, or state violate the interface contract. */
class UsageError : public Error
{
  public:
    using Error::Error;
};

/** @brief Font size, glyph availability, or cache preconditions do not satisfy the text interface requirements. */
class FontUsageError : public UsageError
{
  public:
    using UsageError::UsageError;
};

/** @brief Logical key identifiers used by the library. Count is used only to compute the number of entries. */
enum class Key
{
    Escape,
    Space,
    Enter,
    Left,
    Right,
    Up,
    Down,
    A,
    D,
    S,
    W,
    B,
    C,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    T,
    U,
    V,
    X,
    Y,
    Z,
    Zero,
    One,
    Two,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    Nine,
    Tab,
    Backspace,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    LeftAlt,
    RightAlt,
    LeftSuper,
    RightSuper,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Apostrophe,
    Comma,
    Minus,
    Period,
    Slash,
    Semicolon,
    Equal,
    LeftBracket,
    Backslash,
    RightBracket,
    Grave,
    Count
};
/** @brief Mouse button identifiers that can be queried. Count is used only to compute the number of entries. */
enum class MouseButton
{
    Left,
    Right,
    Middle,
    Count
};

/** @brief Modifier key state captured when a key event fires. */
struct KeyModifiers
{
    /** @brief Whether Shift was held when the event fired. */
    bool shift = false;
    /** @brief Whether Control was held when the event fired. */
    bool control = false;
    /** @brief Whether Alt or Option was held when the event fired. */
    bool alt = false;
    /** @brief Whether Super or Command was held when the event fired. */
    bool super = false;
};

}

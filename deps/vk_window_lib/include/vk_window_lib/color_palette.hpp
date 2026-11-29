/** @file @brief Optional sRGB color palette. Numeric steps run from light to dark, with 50 the lightest and 900 the darkest. */
#pragma once
#include <vk_window_lib/types.hpp>
namespace vk_window_lib
{

inline constexpr Color color_black = MakeColor(0, 0, 0, 1);
inline constexpr Color color_white = MakeColor(1, 1, 1, 1);
/** @brief Transparent black with zero RGB and alpha. */
inline constexpr Color color_transparent = MakeColor(0, 0, 0, 0);
inline constexpr Color color_red = MakeColor(1, 0, 0, 1);
inline constexpr Color color_green = MakeColor(0, 1, 0, 1);
inline constexpr Color color_blue = MakeColor(0, 0, 1, 1);
inline constexpr Color color_yellow = MakeColor(1, 1, 0, 1);
inline constexpr Color color_cyan = MakeColor(0, 1, 1, 1);
inline constexpr Color color_magenta = MakeColor(1, 0, 1, 1);

inline constexpr Color color_blue_50 = MakeColor(239 / 255.0f, 246 / 255.0f, 1.0f, 1.0f);
inline constexpr Color color_blue_100 = MakeColor(219 / 255.0f, 234 / 255.0f, 254 / 255.0f, 1.0f);
inline constexpr Color color_blue_200 = MakeColor(191 / 255.0f, 219 / 255.0f, 254 / 255.0f, 1.0f);
inline constexpr Color color_blue_300 = MakeColor(147 / 255.0f, 197 / 255.0f, 253 / 255.0f, 1.0f);
inline constexpr Color color_blue_400 = MakeColor(96 / 255.0f, 165 / 255.0f, 250 / 255.0f, 1.0f);
inline constexpr Color color_blue_500 = MakeColor(59 / 255.0f, 130 / 255.0f, 246 / 255.0f, 1.0f);
inline constexpr Color color_blue_600 = MakeColor(37 / 255.0f, 99 / 255.0f, 235 / 255.0f, 1.0f);
inline constexpr Color color_blue_700 = MakeColor(29 / 255.0f, 78 / 255.0f, 216 / 255.0f, 1.0f);
inline constexpr Color color_blue_800 = MakeColor(30 / 255.0f, 64 / 255.0f, 175 / 255.0f, 1.0f);
inline constexpr Color color_blue_900 = MakeColor(30 / 255.0f, 58 / 255.0f, 138 / 255.0f, 1.0f);
inline constexpr Color color_sky_50 = MakeColor(240 / 255.0f, 249 / 255.0f, 1.0f, 1.0f);
inline constexpr Color color_sky_100 = MakeColor(224 / 255.0f, 242 / 255.0f, 254 / 255.0f, 1.0f);
inline constexpr Color color_sky_200 = MakeColor(186 / 255.0f, 230 / 255.0f, 253 / 255.0f, 1.0f);
inline constexpr Color color_sky_300 = MakeColor(125 / 255.0f, 211 / 255.0f, 252 / 255.0f, 1.0f);
inline constexpr Color color_sky_400 = MakeColor(56 / 255.0f, 189 / 255.0f, 248 / 255.0f, 1.0f);
inline constexpr Color color_sky_500 = MakeColor(14 / 255.0f, 165 / 255.0f, 233 / 255.0f, 1.0f);
inline constexpr Color color_sky_600 = MakeColor(2 / 255.0f, 132 / 255.0f, 199 / 255.0f, 1.0f);
inline constexpr Color color_sky_700 = MakeColor(3 / 255.0f, 105 / 255.0f, 161 / 255.0f, 1.0f);
inline constexpr Color color_sky_800 = MakeColor(7 / 255.0f, 89 / 255.0f, 133 / 255.0f, 1.0f);
inline constexpr Color color_sky_900 = MakeColor(12 / 255.0f, 74 / 255.0f, 110 / 255.0f, 1.0f);
inline constexpr Color color_green_50 = MakeColor(240 / 255.0f, 253 / 255.0f, 244 / 255.0f, 1.0f);
inline constexpr Color color_green_100 = MakeColor(220 / 255.0f, 252 / 255.0f, 231 / 255.0f, 1.0f);
inline constexpr Color color_green_200 = MakeColor(187 / 255.0f, 247 / 255.0f, 208 / 255.0f, 1.0f);
inline constexpr Color color_green_300 = MakeColor(134 / 255.0f, 239 / 255.0f, 172 / 255.0f, 1.0f);
inline constexpr Color color_green_400 = MakeColor(74 / 255.0f, 222 / 255.0f, 128 / 255.0f, 1.0f);
inline constexpr Color color_green_500 = MakeColor(34 / 255.0f, 197 / 255.0f, 94 / 255.0f, 1.0f);
inline constexpr Color color_green_600 = MakeColor(22 / 255.0f, 163 / 255.0f, 74 / 255.0f, 1.0f);
inline constexpr Color color_green_700 = MakeColor(21 / 255.0f, 128 / 255.0f, 61 / 255.0f, 1.0f);
inline constexpr Color color_green_800 = MakeColor(22 / 255.0f, 101 / 255.0f, 52 / 255.0f, 1.0f);
inline constexpr Color color_green_900 = MakeColor(20 / 255.0f, 83 / 255.0f, 45 / 255.0f, 1.0f);
inline constexpr Color color_amber_50 = MakeColor(1.0f, 251 / 255.0f, 235 / 255.0f, 1.0f);
inline constexpr Color color_amber_100 = MakeColor(254 / 255.0f, 243 / 255.0f, 199 / 255.0f, 1.0f);
inline constexpr Color color_amber_200 = MakeColor(253 / 255.0f, 230 / 255.0f, 138 / 255.0f, 1.0f);
inline constexpr Color color_amber_300 = MakeColor(252 / 255.0f, 211 / 255.0f, 77 / 255.0f, 1.0f);
inline constexpr Color color_amber_400 = MakeColor(251 / 255.0f, 191 / 255.0f, 36 / 255.0f, 1.0f);
inline constexpr Color color_amber_500 = MakeColor(245 / 255.0f, 158 / 255.0f, 11 / 255.0f, 1.0f);
inline constexpr Color color_amber_600 = MakeColor(217 / 255.0f, 119 / 255.0f, 6 / 255.0f, 1.0f);
inline constexpr Color color_amber_700 = MakeColor(180 / 255.0f, 83 / 255.0f, 9 / 255.0f, 1.0f);
inline constexpr Color color_amber_800 = MakeColor(146 / 255.0f, 64 / 255.0f, 14 / 255.0f, 1.0f);
inline constexpr Color color_amber_900 = MakeColor(120 / 255.0f, 53 / 255.0f, 15 / 255.0f, 1.0f);
inline constexpr Color color_orange_50 = MakeColor(1.0f, 247 / 255.0f, 237 / 255.0f, 1.0f);
inline constexpr Color color_orange_100 = MakeColor(1.0f, 237 / 255.0f, 213 / 255.0f, 1.0f);
inline constexpr Color color_orange_200 = MakeColor(254 / 255.0f, 215 / 255.0f, 170 / 255.0f, 1.0f);
inline constexpr Color color_orange_300 = MakeColor(253 / 255.0f, 186 / 255.0f, 116 / 255.0f, 1.0f);
inline constexpr Color color_orange_400 = MakeColor(251 / 255.0f, 146 / 255.0f, 60 / 255.0f, 1.0f);
inline constexpr Color color_orange_500 = MakeColor(249 / 255.0f, 115 / 255.0f, 22 / 255.0f, 1.0f);
inline constexpr Color color_orange_600 = MakeColor(234 / 255.0f, 88 / 255.0f, 12 / 255.0f, 1.0f);
inline constexpr Color color_orange_700 = MakeColor(194 / 255.0f, 65 / 255.0f, 12 / 255.0f, 1.0f);
inline constexpr Color color_orange_800 = MakeColor(154 / 255.0f, 52 / 255.0f, 18 / 255.0f, 1.0f);
inline constexpr Color color_orange_900 = MakeColor(124 / 255.0f, 45 / 255.0f, 18 / 255.0f, 1.0f);
inline constexpr Color color_red_50 = MakeColor(254 / 255.0f, 242 / 255.0f, 242 / 255.0f, 1.0f);
inline constexpr Color color_red_100 = MakeColor(254 / 255.0f, 226 / 255.0f, 226 / 255.0f, 1.0f);
inline constexpr Color color_red_200 = MakeColor(254 / 255.0f, 202 / 255.0f, 202 / 255.0f, 1.0f);
inline constexpr Color color_red_300 = MakeColor(252 / 255.0f, 165 / 255.0f, 165 / 255.0f, 1.0f);
inline constexpr Color color_red_400 = MakeColor(248 / 255.0f, 113 / 255.0f, 113 / 255.0f, 1.0f);
inline constexpr Color color_red_500 = MakeColor(239 / 255.0f, 68 / 255.0f, 68 / 255.0f, 1.0f);
inline constexpr Color color_red_600 = MakeColor(220 / 255.0f, 38 / 255.0f, 38 / 255.0f, 1.0f);
inline constexpr Color color_red_700 = MakeColor(185 / 255.0f, 28 / 255.0f, 28 / 255.0f, 1.0f);
inline constexpr Color color_red_800 = MakeColor(153 / 255.0f, 27 / 255.0f, 27 / 255.0f, 1.0f);
inline constexpr Color color_red_900 = MakeColor(127 / 255.0f, 29 / 255.0f, 29 / 255.0f, 1.0f);
inline constexpr Color color_pink_50 = MakeColor(253 / 255.0f, 242 / 255.0f, 248 / 255.0f, 1.0f);
inline constexpr Color color_pink_100 = MakeColor(252 / 255.0f, 231 / 255.0f, 243 / 255.0f, 1.0f);
inline constexpr Color color_pink_200 = MakeColor(251 / 255.0f, 207 / 255.0f, 232 / 255.0f, 1.0f);
inline constexpr Color color_pink_300 = MakeColor(249 / 255.0f, 168 / 255.0f, 212 / 255.0f, 1.0f);
inline constexpr Color color_pink_400 = MakeColor(244 / 255.0f, 114 / 255.0f, 182 / 255.0f, 1.0f);
inline constexpr Color color_pink_500 = MakeColor(236 / 255.0f, 72 / 255.0f, 153 / 255.0f, 1.0f);
inline constexpr Color color_pink_600 = MakeColor(219 / 255.0f, 39 / 255.0f, 119 / 255.0f, 1.0f);
inline constexpr Color color_pink_700 = MakeColor(190 / 255.0f, 24 / 255.0f, 93 / 255.0f, 1.0f);
inline constexpr Color color_pink_800 = MakeColor(157 / 255.0f, 23 / 255.0f, 77 / 255.0f, 1.0f);
inline constexpr Color color_pink_900 = MakeColor(131 / 255.0f, 24 / 255.0f, 67 / 255.0f, 1.0f);
inline constexpr Color color_purple_50 = MakeColor(250 / 255.0f, 245 / 255.0f, 1.0f, 1.0f);
inline constexpr Color color_purple_100 = MakeColor(243 / 255.0f, 232 / 255.0f, 1.0f, 1.0f);
inline constexpr Color color_purple_200 = MakeColor(233 / 255.0f, 213 / 255.0f, 1.0f, 1.0f);
inline constexpr Color color_purple_300 = MakeColor(216 / 255.0f, 180 / 255.0f, 254 / 255.0f, 1.0f);
inline constexpr Color color_purple_400 = MakeColor(192 / 255.0f, 132 / 255.0f, 252 / 255.0f, 1.0f);
inline constexpr Color color_purple_500 = MakeColor(168 / 255.0f, 85 / 255.0f, 247 / 255.0f, 1.0f);
inline constexpr Color color_purple_600 = MakeColor(147 / 255.0f, 51 / 255.0f, 234 / 255.0f, 1.0f);
inline constexpr Color color_purple_700 = MakeColor(126 / 255.0f, 34 / 255.0f, 206 / 255.0f, 1.0f);
inline constexpr Color color_purple_800 = MakeColor(107 / 255.0f, 33 / 255.0f, 168 / 255.0f, 1.0f);
inline constexpr Color color_purple_900 = MakeColor(88 / 255.0f, 28 / 255.0f, 135 / 255.0f, 1.0f);
inline constexpr Color color_brown_50 = MakeColor(239 / 255.0f, 235 / 255.0f, 233 / 255.0f, 1.0f);
inline constexpr Color color_brown_100 = MakeColor(215 / 255.0f, 204 / 255.0f, 200 / 255.0f, 1.0f);
inline constexpr Color color_brown_200 = MakeColor(188 / 255.0f, 170 / 255.0f, 164 / 255.0f, 1.0f);
inline constexpr Color color_brown_300 = MakeColor(161 / 255.0f, 136 / 255.0f, 127 / 255.0f, 1.0f);
inline constexpr Color color_brown_400 = MakeColor(141 / 255.0f, 110 / 255.0f, 99 / 255.0f, 1.0f);
inline constexpr Color color_brown_500 = MakeColor(121 / 255.0f, 85 / 255.0f, 72 / 255.0f, 1.0f);
inline constexpr Color color_brown_600 = MakeColor(109 / 255.0f, 76 / 255.0f, 65 / 255.0f, 1.0f);
inline constexpr Color color_brown_700 = MakeColor(93 / 255.0f, 64 / 255.0f, 55 / 255.0f, 1.0f);
inline constexpr Color color_brown_800 = MakeColor(78 / 255.0f, 52 / 255.0f, 46 / 255.0f, 1.0f);
inline constexpr Color color_brown_900 = MakeColor(62 / 255.0f, 39 / 255.0f, 35 / 255.0f, 1.0f);
inline constexpr Color color_gray_50 = MakeColor(249 / 255.0f, 250 / 255.0f, 251 / 255.0f, 1.0f);
inline constexpr Color color_gray_100 = MakeColor(243 / 255.0f, 244 / 255.0f, 246 / 255.0f, 1.0f);
inline constexpr Color color_gray_200 = MakeColor(229 / 255.0f, 231 / 255.0f, 235 / 255.0f, 1.0f);
inline constexpr Color color_gray_300 = MakeColor(209 / 255.0f, 213 / 255.0f, 219 / 255.0f, 1.0f);
inline constexpr Color color_gray_400 = MakeColor(156 / 255.0f, 163 / 255.0f, 175 / 255.0f, 1.0f);
inline constexpr Color color_gray_500 = MakeColor(107 / 255.0f, 114 / 255.0f, 128 / 255.0f, 1.0f);
inline constexpr Color color_gray_600 = MakeColor(75 / 255.0f, 85 / 255.0f, 99 / 255.0f, 1.0f);
inline constexpr Color color_gray_700 = MakeColor(55 / 255.0f, 65 / 255.0f, 81 / 255.0f, 1.0f);
inline constexpr Color color_gray_800 = MakeColor(31 / 255.0f, 41 / 255.0f, 55 / 255.0f, 1.0f);
inline constexpr Color color_gray_900 = MakeColor(17 / 255.0f, 24 / 255.0f, 39 / 255.0f, 1.0f);

/** @brief Palette alias suggested for primary emphasis. */
inline constexpr Color color_primary = color_blue_500;
/** @brief Palette alias suggested for success emphasis. */
inline constexpr Color color_success = color_green_500;
/** @brief Palette alias suggested for warning emphasis. */
inline constexpr Color color_warning = color_amber_500;
/** @brief Palette alias suggested for danger emphasis. */
inline constexpr Color color_danger = color_red_500;
/** @brief Palette alias suggested for info emphasis. */
inline constexpr Color color_info = color_sky_500;

}

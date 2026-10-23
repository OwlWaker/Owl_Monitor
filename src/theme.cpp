// theme.cpp - 主题（仿 visual_ui 的一职责一文件）

#include "system.hpp"
#include "ui.hpp"

// —— 当前配色定义与系统深浅色同步 ——
// Active palette definitions, refreshed from the macOS system appearance
Color kNavBg, kCardBg, kBorder, kShadow, kRowBg, kRowAltBg, kHeadBg, kSelBg, kText, kSubText, kDimText,
    kAccent, kHoverBg, kTrack, kBlue, kGreen, kSColor, kYellow, kOrange, kRed, kPurple, kBoxBg, kDivider,
    kRefLine;

namespace theme
{
void Update()
{
    // 系统外观读取在 environment.mm（那里隔离了 CoreFoundation 的 Point/Rect）
    const bool dark = sys::SystemDarkMode();
    if (dark)
    {
        kNavBg = kNavBgDark;
        kCardBg = kCardBgDark;
        kBorder = kBorderDark;
        kShadow = kShadowDark;
        kRowBg = kRowBgDark;
        kRowAltBg = kRowAltBgDark;
        kHeadBg = kHeadBgDark;
        kSelBg = kSelBgDark;
        kText = kTextDark;
        kSubText = kSubTextDark;
        kDimText = kDimTextDark;
        kAccent = kAccentDark;
        kHoverBg = kHoverBgDark;
        kTrack = kTrackDark;
        kBlue = kBlueDark;
        kGreen = kGreenDark;
        kSColor = kSColorDark;
        kYellow = kYellowDark;
        kOrange = kOrangeDark;
        kRed = kRedDark;
        kPurple = kPurpleDark;
        kBoxBg = kBoxBgDark;
        kDivider = kDividerDark;
        kRefLine = kRefLineDark;
    }
    else
    {
        kNavBg = kNavBgLight;
        kCardBg = kCardBgLight;
        kBorder = kBorderLight;
        kShadow = kShadowLight;
        kRowBg = kRowBgLight;
        kRowAltBg = kRowAltBgLight;
        kHeadBg = kHeadBgLight;
        kSelBg = kSelBgLight;
        kText = kTextLight;
        kSubText = kSubTextLight;
        kDimText = kDimTextLight;
        kAccent = kAccentLight;
        kHoverBg = kHoverBgLight;
        kTrack = kTrackLight;
        kBlue = kBlueLight;
        kGreen = kGreenLight;
        kSColor = kSColorLight;
        kYellow = kYellowLight;
        kOrange = kOrangeLight;
        kRed = kRedLight;
        kPurple = kPurpleLight;
        kBoxBg = kBoxBgLight;
        kDivider = kDividerLight;
        kRefLine = kRefLineLight;
    }
}
} // namespace theme

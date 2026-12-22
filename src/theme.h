#pragma once

// Every colour and size of the node canvas. Change the look here, nowhere else.

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "IconsFontAwesome6.h"

enum class NodeCategory { Source, Effect, Output, Device, Channel };
enum class SignalKind { Float, Integer, Vector, Binary, Unknown };

struct Theme
{
    // canvas
    ImU32 canvas, grid, wire_outline;
    // node
    ImU32 node_body, node_border, node_shadow, header_text, header_off, text, text_dim, selection, warning, error;
    // rows on a node
    ImU32 row, row_fill, row_hover, check_off, check_on, alert;
    // scope and level
    ImU32 scope_background, scope_axis, scope_in, change_small, change_medium, change_strong;
    ImU32 level_empty, level_ok, level_loud, level_hot;

    ImU32 category[5];
    ImU32 signal[5];
    ImU32 stripe[5];
};

// Sizes at 100 % zoom, in pixels
namespace NodeSize
{
constexpr float Width = 212.0f, Header = 32.0f, Stripe = 3.0f, Rounding = 8.0f, Margin = 12.0f;
constexpr float PortRow = 24.0f, PortTop = 12.0f, Socket = 7.0f;
constexpr float RowStep = 28.0f, RowBox = 22.0f, Scope = 62.0f, TwoScopes = 92.0f, ScopeGap = 8.0f, Level = 24.0f, Bottom = 8.0f;
}

inline const char* CategoryName(NodeCategory c)
{
    static const char* names[] = {"Source", "Effect or processing", "Output or recorder", "Device", "Channel"};
    return names[(int)c];
}

inline const char* CategoryIcon(NodeCategory c)
{
    static const char* icons[] = {ICON_FA_RIGHT_FROM_BRACKET, ICON_FA_SLIDERS, ICON_FA_RIGHT_TO_BRACKET, ICON_FA_MICROCHIP, ICON_FA_WAVE_SQUARE};
    return icons[(int)c];
}

inline const char* SignalKindName(SignalKind k)
{
    static const char* names[] = {"Decimal numbers", "Whole numbers", "Vector, such as an FFT", "Struct or binary", "Unknown or not connected"};
    return names[(int)k];
}

namespace theme_detail
{
constexpr ImU32 Rgb(unsigned int hex, unsigned int alpha = 255)
{
    return IM_COL32((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, alpha);
}

inline const Theme Dark = {
    Rgb(0x1d1f23), Rgb(0x25282d), Rgb(0x121316),
    Rgb(0x2e3137), Rgb(0x121316), Rgb(0x000000, 70), Rgb(0xffffff), Rgb(0x4a4e56), Rgb(0xe6e8eb), Rgb(0xa4a9b1), Rgb(0xffffff), Rgb(0xffb02e), Rgb(0xff5a4f),
    Rgb(0x1f2126), Rgb(0x51617c), Rgb(0xffffff, 18), Rgb(0x3a3e46), Rgb(0x5b87cf), Rgb(0xc77d1e),
    Rgb(0x14161a), Rgb(0x2a2e35), Rgb(0x6fc7f5), Rgb(0xffd84d), Rgb(0xff9d42), Rgb(0xff5a4f),
    Rgb(0x1f2126), Rgb(0x63bf7a), Rgb(0xe3c04f), Rgb(0xe5655b),
    {Rgb(0x3c8c5a), Rgb(0x3f6db3), Rgb(0xa34f86), Rgb(0x2f8089), Rgb(0x74803a)},
    {Rgb(0x6fc7f5), Rgb(0x86d98f), Rgb(0xc79bf0), Rgb(0xf0a673), Rgb(0x8b9098)},
    {Rgb(0x70d6ff), Rgb(0xffd670), Rgb(0xff9770), Rgb(0xe9ff70), Rgb(0xff70a6)},
};

inline const Theme Light = {
    Rgb(0xeceef1), Rgb(0xdfe2e6), Rgb(0xffffff),
    Rgb(0xffffff), Rgb(0xb9bec6), Rgb(0x000000, 30), Rgb(0xffffff), Rgb(0x9aa0a8), Rgb(0x22252a), Rgb(0x666c75), Rgb(0x1d5fc4), Rgb(0xd98200), Rgb(0xd0342a),
    Rgb(0xeceef1), Rgb(0xb4c8e8), Rgb(0x000000, 14), Rgb(0xc3c8d0), Rgb(0x3f6db3), Rgb(0xe0942f),
    Rgb(0x1b1e23), Rgb(0x343941), Rgb(0x6fc7f5), Rgb(0xffd84d), Rgb(0xff9d42), Rgb(0xff5a4f),
    Rgb(0xdfe2e6), Rgb(0x3f9e58), Rgb(0xc99a17), Rgb(0xd0453a),
    {Rgb(0x3c8c5a), Rgb(0x3f6db3), Rgb(0xa34f86), Rgb(0x2f8089), Rgb(0x74803a)},
    {Rgb(0x2191cc), Rgb(0x3f9e4a), Rgb(0x8a55c4), Rgb(0xcc6f2c), Rgb(0x7b818a)},
    {Rgb(0x3aa9d8), Rgb(0xe0a800), Rgb(0xe0703f), Rgb(0xa3b81f), Rgb(0xd9477f)},
};
}

inline const Theme& CurrentTheme()
{
    return ImGui::GetStyle().Colors[ImGuiCol_Text].x < 0.5f ? theme_detail::Light : theme_detail::Dark;
}

inline ImU32 WithAlpha(ImU32 color, float alpha)
{
    const unsigned int a = (unsigned int)(((color >> IM_COL32_A_SHIFT) & 255) * alpha);
    return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

// The windows around the canvas, so the whole app looks like one thing.
inline void ApplyThemeToImGui()
{
    using theme_detail::Rgb;
    ImGuiStyle& style = ImGui::GetStyle();
    style.FrameRounding = 4.0f;
    style.PopupRounding = 6.0f;
    style.GrabRounding = 3.0f;
    style.ScrollbarRounding = 6.0f;
    style.TabRounding = 4.0f;
    if (&CurrentTheme() == &theme_detail::Light)
        return;
    const auto set = [&](ImGuiCol which, unsigned int hex) { style.Colors[which] = ImGui::ColorConvertU32ToFloat4(Rgb(hex)); };
    set(ImGuiCol_Text, 0xe6e8eb);
    set(ImGuiCol_TextDisabled, 0xa4a9b1);
    set(ImGuiCol_WindowBg, 0x1d1f23);
    set(ImGuiCol_PopupBg, 0x26292e);
    set(ImGuiCol_Border, 0x3a3e46);
    set(ImGuiCol_FrameBg, 0x2e3137);
    set(ImGuiCol_FrameBgHovered, 0x3a3e46);
    set(ImGuiCol_FrameBgActive, 0x454a54);
    set(ImGuiCol_TitleBg, 0x17191c);
    set(ImGuiCol_TitleBgActive, 0x17191c);
    set(ImGuiCol_TitleBgCollapsed, 0x17191c);
    set(ImGuiCol_Tab, 0x17191c);
    set(ImGuiCol_TabHovered, 0x3a3e46);
    set(ImGuiCol_TabSelected, 0x2e3137);
    set(ImGuiCol_TabSelectedOverline, 0x5b87cf);
    set(ImGuiCol_TabDimmed, 0x17191c);
    set(ImGuiCol_TabDimmedSelected, 0x2e3137);
    set(ImGuiCol_TabDimmedSelectedOverline, 0x2e3137);
    set(ImGuiCol_Button, 0x3a3e46);
    set(ImGuiCol_ButtonHovered, 0x51617c);
    set(ImGuiCol_ButtonActive, 0x5b87cf);
    set(ImGuiCol_Header, 0x3a3e46);
    set(ImGuiCol_HeaderHovered, 0x454a54);
    set(ImGuiCol_HeaderActive, 0x51617c);
    set(ImGuiCol_Separator, 0x3a3e46);
    set(ImGuiCol_CheckMark, 0x6fc7f5);
}

#include "gui/ui_theme.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>

namespace ua
{
namespace ui
{

Palette pal{};

namespace
{

ImFont* g_regular = nullptr;
ImFont* g_semibold = nullptr;

struct Accent
{
    const char* name;
    ImU32 base;    // primary accent
    ImU32 bright;  // hover / highlight
};

// The five orbital accents. Every theme shares the same deep-space base so a
// switch only moves the highlight colour, never the density of the interface.
constexpr Accent kAccents[kThemeCount] = {
    { "Orbit",   IM_COL32(135,  85, 246, 255), IM_COL32(168, 117, 255, 255) },
    { "Ice",     IM_COL32( 59, 158, 255, 255), IM_COL32(111, 193, 255, 255) },
    { "Emerald", IM_COL32( 23, 201, 139, 255), IM_COL32( 78, 227, 174, 255) },
    { "Rose",    IM_COL32(242,  82, 140, 255), IM_COL32(255, 127, 174, 255) },
    { "Amber",   IM_COL32(240, 166,  60, 255), IM_COL32(255, 198, 107, 255) },
};

ImU32 withAlpha(ImU32 color, int alpha)
{
    return (color & 0x00FFFFFFu) | (static_cast<ImU32>(std::clamp(alpha, 0, 255)) << IM_COL32_A_SHIFT);
}

} // namespace

const char* themeName(int theme)
{
    return kAccents[std::clamp(theme, 0, kThemeCount - 1)].name;
}

ImFont* fontRegular() { return g_regular; }
ImFont* fontSemibold() { return g_semibold ? g_semibold : g_regular; }

void loadFonts(const std::string& exeDir)
{
    ImGuiIO& io = ImGui::GetIO();

    // Segoe UI is present on every supported Windows build and matches the
    // Inter/Geist feel of the design without shipping an extra font file.
    char windir[MAX_PATH]{};
    std::filesystem::path fonts;
    if (GetWindowsDirectoryA(windir, MAX_PATH) > 0)
        fonts = std::filesystem::path(windir) / "Fonts";

    std::error_code ec;
    const auto tryLoad = [&](const std::filesystem::path& path) -> ImFont* {
        if (path.empty() || !std::filesystem::exists(path, ec))
            return nullptr;
        return io.Fonts->AddFontFromFileTTF(path.string().c_str(), 0.0f);
    };

    if (!fonts.empty())
    {
        g_regular = tryLoad(fonts / "segoeui.ttf");
        g_semibold = tryLoad(fonts / "seguisb.ttf");
    }
    if (!g_regular)
        g_regular = tryLoad(std::filesystem::path(exeDir) / "Roboto-Medium.ttf");
    if (!g_semibold)
        g_semibold = g_regular;
    if (g_regular)
        io.FontDefault = g_regular;
}

void applyStyle(int theme)
{
    const Accent& accent = kAccents[std::clamp(theme, 0, kThemeCount - 1)];

    pal.bg            = IM_COL32(  8,  10,  18, 255); // #080A12
    pal.bgAlt         = IM_COL32( 13,  17,  28, 255); // #0D111C
    pal.card          = IM_COL32( 17,  22,  37, 209); // #111625 @ 0.82
    pal.cardHi        = IM_COL32( 21,  27,  43, 255); // #151B2B
    pal.cardHover     = IM_COL32( 27,  34,  53, 255);
    pal.border        = IM_COL32(150, 160, 200,  46); // rgba(150,160,200,0.18)
    pal.borderStrong  = IM_COL32(150, 160, 200,  82);
    pal.text          = IM_COL32(244, 245, 251, 255); // #F4F5FB
    pal.textSecondary = IM_COL32(163, 172, 194, 255); // #A3ACC2
    pal.textMuted     = IM_COL32(121, 131, 156, 255); // #79839C
    pal.accent        = accent.base;
    pal.accentBright  = accent.bright;
    pal.accentSoft    = withAlpha(accent.base, 54);
    pal.accentGlow    = withAlpha(accent.base, 26);
    pal.success       = IM_COL32( 45, 212, 167, 255);
    pal.warning       = IM_COL32(240, 169,  74, 255);
    pal.danger        = IM_COL32(255,  92, 122, 255);
    pal.track         = IM_COL32( 39,  47,  68, 255);

    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 12.0f;
    s.ChildRounding = Metric::cardRounding;
    s.FrameRounding = 7.0f;
    s.GrabRounding = 6.0f;
    s.PopupRounding = 9.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.PopupBorderSize = 1.0f;
    s.WindowPadding = ImVec2(12, 12);
    s.FramePadding = ImVec2(9, 5);
    s.ItemSpacing = ImVec2(8, 6);
    s.ItemInnerSpacing = ImVec2(6, 4);
    s.ScrollbarSize = 8.0f;
    s.ScrollbarRounding = 4.0f;
    s.GrabMinSize = 10.0f;
    s.FontSizeBase = FontSize::body;

    const auto col = [](ImU32 value) { return ImGui::ColorConvertU32ToFloat4(value); };
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                  = col(pal.text);
    c[ImGuiCol_TextDisabled]          = col(pal.textMuted);
    c[ImGuiCol_WindowBg]              = col(pal.bg);
    c[ImGuiCol_ChildBg]               = col(pal.card);
    c[ImGuiCol_PopupBg]               = col(pal.cardHi);
    c[ImGuiCol_Border]                = col(pal.border);
    c[ImGuiCol_BorderShadow]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]               = col(pal.cardHi);
    c[ImGuiCol_FrameBgHovered]        = col(pal.cardHover);
    c[ImGuiCol_FrameBgActive]         = col(pal.cardHover);
    c[ImGuiCol_Button]                = col(pal.cardHi);
    c[ImGuiCol_ButtonHovered]         = col(pal.cardHover);
    c[ImGuiCol_ButtonActive]          = col(pal.accentSoft);
    c[ImGuiCol_CheckMark]             = col(pal.accentBright);
    c[ImGuiCol_SliderGrab]            = col(pal.accentBright);
    c[ImGuiCol_SliderGrabActive]      = col(pal.accentBright);
    c[ImGuiCol_Header]                = col(pal.accentSoft);
    c[ImGuiCol_HeaderHovered]         = col(pal.cardHover);
    c[ImGuiCol_HeaderActive]          = col(pal.accentSoft);
    c[ImGuiCol_ScrollbarBg]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]         = col(pal.border);
    c[ImGuiCol_ScrollbarGrabHovered]  = col(pal.borderStrong);
    c[ImGuiCol_ScrollbarGrabActive]   = col(pal.accent);
    c[ImGuiCol_Separator]             = col(pal.border);
    c[ImGuiCol_SeparatorHovered]      = col(pal.borderStrong);
    c[ImGuiCol_ResizeGrip]            = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableBorderLight]      = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableBorderStrong]     = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableHeaderBg]         = col(pal.cardHi);
    c[ImGuiCol_TableRowBg]            = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_NavCursor]             = col(pal.accent);
    ImVec4 selection = col(pal.accent);
    selection.w = 0.45f;
    c[ImGuiCol_TextSelectedBg] = selection;
}

} // namespace ui
} // namespace ua

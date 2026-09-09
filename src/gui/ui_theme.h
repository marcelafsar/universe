#pragma once

#include "imgui.h"

#include <string>

namespace ua
{
namespace ui
{

// Flat colour-token set. Widgets never hard-code a colour: they read from the
// active palette so a theme switch repaints the whole interface at once.
struct Palette
{
    ImU32 bg;             // window background
    ImU32 bgAlt;          // title bar / sidebar rail
    ImU32 card;           // card surface
    ImU32 cardHi;         // elevated surface: inputs, telemetry strips, segments
    ImU32 cardHover;
    ImU32 border;
    ImU32 borderStrong;
    ImU32 text;           // primary copy
    ImU32 textSecondary;  // descriptions
    ImU32 textMuted;      // labels, footers
    ImU32 accent;         // brand accent
    ImU32 accentBright;   // hover / highlight accent
    ImU32 accentSoft;     // low-alpha accent fill (active nav, active segment)
    ImU32 accentGlow;     // very low-alpha accent (glows, indicator halo)
    ImU32 success;
    ImU32 warning;
    ImU32 danger;
    ImU32 track;          // inactive slider / toggle track
};

// Active palette. Repointed by applyStyle().
extern Palette pal;

// Unscaled base font sizes (see ImGuiStyle::FontSizeBase). Names avoid the
// Windows headers' `small` macro on purpose.
struct FontSize
{
    static constexpr float pageTitle = 22.0f;
    static constexpr float cardTitle = 13.0f;
    static constexpr float body      = 14.0f;
    static constexpr float hint      = 12.5f;
    static constexpr float micro     = 11.0f;
};

// Shared control metrics. Kept in one place so density stays consistent.
struct Metric
{
    static constexpr float toggleWidth   = 40.0f;
    static constexpr float toggleHeight  = 22.0f;
    static constexpr float sliderTrack   = 5.0f;   // full track thickness
    static constexpr float sliderKnob    = 7.5f;   // knob radius
    static constexpr float sliderRow     = 30.0f;  // one label/slider/value row
    static constexpr float valueWidth    = 62.0f;
    static constexpr float buttonHeight  = 32.0f;
    static constexpr float segmentHeight = 32.0f;
    static constexpr float cardRounding  = 11.0f;
    static constexpr float infoHitBox    = 16.0f;  // hover target for info icons
    static constexpr float infoGlyph     = 12.5f;  // drawn size of an info icon
};

constexpr int kThemeCount = 5;
const char* themeName(int theme);

// Loads the UI typeface: Segoe UI (regular + semibold) when the system has it,
// otherwise the Roboto shipped next to the exe, otherwise the ImGui default.
void loadFonts(const std::string& exeDir);
ImFont* fontRegular();
ImFont* fontSemibold();

// Applies palette + ImGuiStyle for the given theme index (0..kThemeCount-1).
void applyStyle(int theme);

} // namespace ui
} // namespace ua

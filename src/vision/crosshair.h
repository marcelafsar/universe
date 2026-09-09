#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace ua
{

// Custom crosshair styles. Persisted as int — never reorder.
enum class CrosshairStyle : int
{
    Cross = 0,
    Dot = 1,
    CrossDot = 2,
    Circle = 3,
    CircleDot = 4,
    Tee = 5,
};

// ONE settings source for the preview, the overlay, and persistence.
// Visual-only: offsets move the drawing, never detection/FOV/aim state.
struct CrosshairSettings
{
    bool enabled = false;                 // master toggle, default OFF
    int style = 0;                        // CrosshairStyle as int
    int length = 6;                       // arm length, px (1..30)
    int gap = 3;                          // center gap, px (0..20)
    int thickness = 2;                    // arm/ring width, px (1..8)
    bool centerDot = false;
    int dotSize = 2;                      // dot radius, px (1..10)
    uint32_t color = 0xFFFFFFFF;          // ARGB white
    float opacity = 1.0f;                 // 0.1..1
    bool outline = true;
    int outlineThickness = 1;             // added each side, px (1..5)
    uint32_t outlineColor = 0xFF000000;   // ARGB black
    float outlineOpacity = 1.0f;          // 0.1..1
    int circleRadius = 8;                 // px (2..30)
    float rotation = 0.0f;                // degrees (0..45)
    int offsetX = 0;                      // visual only (-100..100)
    int offsetY = 0;                      // visual only (-100..100)
    // ---- Advanced ----
    bool independentArms = false;         // per-arm lengths below
    int topLength = 6;                    // px (1..30)
    int bottomLength = 6;                 // px (1..30)
    int leftLength = 6;                   // px (1..30)
    int rightLength = 6;                  // px (1..30)
    bool separateDotColor = false;        // dot uses dotColor instead of color
    uint32_t dotColor = 0xFFFFFFFF;       // ARGB white
};

// Flat primitives. The builder emits outline geometry and main geometry
// separately; every backend draws outline first, then main on top.
struct XHLine
{
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0, width = 1;
    uint32_t color = 0xFFFFFFFF;
    float opacity = 1.0f;
};
struct XHRing
{
    float cx = 0, cy = 0, radius = 8, width = 2;
    uint32_t color = 0xFFFFFFFF;
    float opacity = 1.0f;
};
struct XHDot
{
    float cx = 0, cy = 0, radius = 2;
    uint32_t color = 0xFFFFFFFF;
    float opacity = 1.0f;
};
struct CrosshairGeometry
{
    std::vector<XHLine> lines;
    std::vector<XHRing> rings;
    std::vector<XHDot> dots;
    bool empty() const { return lines.empty() && rings.empty() && dots.empty(); }
};
struct CrosshairDraw
{
    CrosshairGeometry outline; // draw first
    CrosshairGeometry main;    // draw over it
};

// Builds both passes for a center point. Pure: same input, same output,
// shared by the overlay, the debug preview, and the UI preview.
CrosshairDraw buildCrosshair(const CrosshairSettings& s, float cx, float cy);

// Styles with an inherent dot ignore the centerDot toggle (no double dots).
bool styleHasDot(int style);

// Clamp every field into its valid range. Runs on config load.
void sanitizeCrosshair(CrosshairSettings& s);

// The one built-in profile: clean FPS crosshair. Immutable, undeletable.
CrosshairSettings defaultCrosshair();

// Appearance equality (ignores the master toggle).
bool crosshairLooksSame(const CrosshairSettings& a, const CrosshairSettings& b);

} // namespace ua

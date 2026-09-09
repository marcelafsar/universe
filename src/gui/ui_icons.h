#pragma once

#include "imgui.h"

#include <windows.h>

namespace ua
{
namespace ui
{
namespace icon
{

// Line-drawn glyph set. Everything is vector so the same call renders crisply
// at 12 px inside a card header and at 22 px in the navigation rail.
enum Id
{
    None = 0,
    Aim,
    Eye,
    Gear,
    Capture,
    Model,
    Display,
    Mouse,
    Palette,
    Save,
    Reload,
    Exit,
    Info,
    Trigger,
    Window,
    Bolt,
    Minimize,
    Close,
    Lock,
};

// Draws `id` centred on `center`, fitting a box of `size` pixels.
void draw(ImDrawList* dl, Id id, ImVec2 center, float size, ImU32 color, float thickness = 1.5f);

// The Universe mark: violet orbital ring, tilted orbit band and corner spark.
// `radius` is the outer radius of the ring's glow-free body.
void drawLogo(ImDrawList* dl, ImVec2 center, float radius, ImU32 accent,
              ImU32 accentBright, float alpha = 1.0f, bool glow = true);

// Rasterises the same mark into a Win32 icon (16/24/32/64 all render cleanly).
// Caller owns the handle and must DestroyIcon() it.
HICON createAppIcon(int pixels);

// ---- animated deep-space backdrop (startup / unlock screens only) --------
// Slow diagonal starfield. Star state lives in normalised coordinates and is
// advanced by `dt`, so movement is framerate independent and a window resize
// never teleports the field. Costs one draw call worth of vertices.
void drawStarfield(ImDrawList* dl, ImVec2 min, ImVec2 max, float dt);

// Black hole with a rotating accretion disc. `time` drives the rotation only:
// nothing else in the interface moves with it.
void drawBlackHole(ImDrawList* dl, ImVec2 center, float radius, float time,
                   ImU32 accent, ImU32 accentBright, float alpha);

// Small indeterminate arc spinner for the loading screen.
void drawSpinner(ImDrawList* dl, ImVec2 center, float radius, float time,
                 ImU32 color, float thickness = 2.0f);

} // namespace icon
} // namespace ui
} // namespace ua

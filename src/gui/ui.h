#pragma once

// Palette tokens, fonts and applyStyle() live in ui_theme.h; the reusable
// controls in ui_widgets.h. This header is only the entry point the app calls.
#include "gui/ui_theme.h"

namespace ua
{

class App;

namespace ui
{

// High-resolution timing helper (ms since app start).
double nowMs();

// Draws the whole control panel (title bar, navigation rail, active page).
void draw(App* app);

// Window footprint the current startup stage wants: a compact loader, a
// slightly larger unlock window, then the full control panel.
void desiredWindowSize(App* app, int& width, int& height);

} // namespace ui
} // namespace ua

#pragma once

namespace ua
{

class App;

namespace ui
{

// High-resolution timing helper (ms since app start).
double nowMs();

// Sets the global ImGui style (colors, spacing, rounded corners).
void applyStyle(int theme = 0);

// Draws the whole control panel (status bar, tabs, preview pane).
void draw(App* app);

} // namespace ui
} // namespace ua

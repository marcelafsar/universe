#pragma once

#include "gui/ui_theme.h"
#include "gui/ui_icons.h"

#include <cstdint>

namespace ua
{
namespace ui
{

// ---------------------------------------------------------------------------
// Shared component set. Pages compose these; they never restyle controls
// locally, so a palette change repaints every screen at once.
//
// ID convention: every interactive control takes a stable `id` as its first
// argument, separate from the visible label, and scopes itself with PushID.
// Visible text is therefore free to repeat across subsections without ever
// producing a Dear ImGui ID collision.
// ---------------------------------------------------------------------------

// Interface sounds are a global setting, so it is latched once per frame
// instead of threaded through every call site.
void setSoundsEnabled(bool enabled);

// Font helpers. A null face keeps the current one and only changes the size.
void pushFont(float size, bool semibold = false);
void popFont();

// Uppercase label with letter tracking, drawn at the cursor.
void trackedText(const char* text, float size, ImU32 color, float tracking = 1.1f);
ImVec2 trackedTextSize(const char* text, float size, float tracking = 1.1f);

// ---- surfaces ----------------------------------------------------------
// height 0 lets the card size itself to its content.
void beginCard(const char* id, float height = 0.0f);
void endCard();
void cardHeader(const char* id, icon::Id glyph, const char* title,
                const char* subtitle = nullptr, const char* help = nullptr);
// Tracked in-card section label plus an optional inline info tip.
void sectionHeader(const char* id, const char* title, const char* help = nullptr);
void pageHeader(const char* title, const char* subtitle);
// Compact secondary navigation shown under a page title.
bool subTabs(const char* id, const char* const* labels, int count, int* value);
void divider();

// ---- text --------------------------------------------------------------
void secondaryText(const char* fmt, ...);
void mutedText(const char* fmt, ...);
void warningText(const char* fmt, ...);
void colorText(ImU32 color, const char* fmt, ...);
// Small [i] affordance with a generous hover target and a wrapped tooltip.
void infoTip(const char* id, const char* text);

// ---- status ------------------------------------------------------------
void statusDot(ImU32 color, bool pulsing);
void statusBadge(const char* text, ImU32 color, bool pulsing = false);
// Compact label/value cells, e.g. TARGET | INPUT | MODEL | FOV.
void telemetryStrip(const char* const* labels, const char* const* values, int count);

// ---- controls ----------------------------------------------------------
bool toggle(const char* id, bool* value, ImU32 accent);
bool toggleRow(const char* id, const char* label, const char* hint, bool* value, ImU32 accent);

bool sliderInt(const char* id, const char* label, int* value, int low, int high,
               const char* help = nullptr);
bool sliderFloat(const char* id, const char* label, float* value, float low, float high,
                 const char* help = nullptr, const char* format = "%.2f");

enum class ButtonKind
{
    Primary,    // filled accent - one per screen
    Secondary,  // outlined dark
    Ghost,      // borderless
    Danger,     // outlined, reddens on hover
};
bool button(const char* id, const char* label, const ImVec2& size,
            ButtonKind kind = ButtonKind::Secondary, icon::Id glyph = icon::None);

bool segmented(const char* id, const char* const* labels, int count, int* value,
               float height = Metric::segmentHeight);
bool select(const char* id, int* value, const char* const* items, int count);
// Combo with caller-driven contents (used by the monitor list).
bool beginSelect(const char* id, const char* preview);
void endSelect();

bool colorSwatch(const char* id, const char* label, uint32_t* argb);
bool navItem(const char* id, const char* label, icon::Id glyph, bool active,
             float width, float height);

} // namespace ui
} // namespace ua

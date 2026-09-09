#include "gui/ui_widgets.h"

#include "gui/sound_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace ua
{
namespace ui
{

namespace
{

bool g_sounds = true;

// The public imgui.h does not export a pi constant (IM_PI is internal).
constexpr float kPi = 3.14159265358979323846f;

// Exponential approach, framerate independent. `speed` 14-18 lands in the
// 120-180 ms band the design calls for.
float animate(ImGuiID id, float target, float speed)
{
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float value = storage->GetFloat(id, target);
    value += (target - value) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime * speed));
    if (std::fabs(target - value) < 0.001f)
        value = target;
    storage->SetFloat(id, value);
    return value;
}

float animate(const char* key, float target, float speed = 15.0f)
{
    return animate(ImGui::GetID(key), target, speed);
}

float pulse01(float speed = 2.6f)
{
    return 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * speed);
}

ImU32 mix(ImU32 a, ImU32 b, float t)
{
    const ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a);
    const ImVec4 cb = ImGui::ColorConvertU32ToFloat4(b);
    t = std::clamp(t, 0.0f, 1.0f);
    return ImGui::GetColorU32(ImVec4(ca.x + (cb.x - ca.x) * t,
                                     ca.y + (cb.y - ca.y) * t,
                                     ca.z + (cb.z - ca.z) * t,
                                     ca.w + (cb.w - ca.w) * t));
}

ImU32 fade(ImU32 color, float factor)
{
    const float a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) * std::max(0.0f, factor);
    return (color & ~(0xFFu << IM_COL32_A_SHIFT)) |
           (static_cast<ImU32>(std::clamp(a, 0.0f, 255.0f)) << IM_COL32_A_SHIFT);
}

// Hover tick on the rising edge only, so a stationary cursor stays silent.
void hoverSound()
{
    if (!g_sounds || !ImGui::IsItemHovered())
        return;
    static ImGuiID last = 0;
    const ImGuiID id = ImGui::GetItemID();
    if (id != last)
    {
        last = id;
        SoundFX::hover();
    }
}

void clickSound()
{
    if (g_sounds)
        SoundFX::click();
}

void formatted(ImU32 color, const char* fmt, va_list args)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextV(fmt, args);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

// Soft outer glow used behind the primary button.
void glowRect(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 color, float rounding, int layers = 4)
{
    for (int i = layers; i >= 1; --i)
    {
        const float spread = static_cast<float>(i) * 2.0f;
        dl->AddRect(ImVec2(min.x - spread, min.y - spread),
                    ImVec2(max.x + spread, max.y + spread),
                    fade(color, 0.30f / static_cast<float>(i)),
                    rounding + spread, 0, 2.0f);
    }
}

} // namespace

void setSoundsEnabled(bool enabled) { g_sounds = enabled; }

void pushFont(float size, bool semibold)
{
    ImGui::PushFont(semibold ? fontSemibold() : fontRegular(), size);
}

void popFont() { ImGui::PopFont(); }

ImVec2 trackedTextSize(const char* text, float size, float tracking)
{
    pushFont(size, true);
    ImFont* font = ImGui::GetFont();
    const float scaled = ImGui::GetFontSize();
    float width = 0.0f;
    for (const char* c = text; *c; ++c)
    {
        const char glyph[2] = { *c, 0 };
        width += font->CalcTextSizeA(scaled, FLT_MAX, 0.0f, glyph).x + tracking;
    }
    const float height = ImGui::GetTextLineHeight();
    popFont();
    return ImVec2(std::max(0.0f, width - tracking), height);
}

void trackedText(const char* text, float size, ImU32 color, float tracking)
{
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    pushFont(size, true);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float scaled = ImGui::GetFontSize();
    float x = origin.x;
    for (const char* c = text; *c; ++c)
    {
        const char glyph[2] = { *c, 0 };
        dl->AddText(font, scaled, ImVec2(x, origin.y), color, glyph);
        x += font->CalcTextSizeA(scaled, FLT_MAX, 0.0f, glyph).x + tracking;
    }
    const float height = ImGui::GetTextLineHeight();
    popFont();
    ImGui::Dummy(ImVec2(std::max(0.0f, x - origin.x - tracking), height));
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------
void secondaryText(const char* fmt, ...)
{
    pushFont(FontSize::hint);
    va_list args; va_start(args, fmt);
    formatted(pal.textSecondary, fmt, args);
    va_end(args);
    popFont();
}

void mutedText(const char* fmt, ...)
{
    pushFont(FontSize::hint);
    va_list args; va_start(args, fmt);
    formatted(pal.textMuted, fmt, args);
    va_end(args);
    popFont();
}

void warningText(const char* fmt, ...)
{
    // Amber bar + copy, kept visually distinct from ordinary descriptions.
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::Indent(9.0f);
    pushFont(FontSize::hint);
    va_list args; va_start(args, fmt);
    formatted(pal.warning, fmt, args);
    va_end(args);
    popFont();
    ImGui::Unindent(9.0f);
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(start.x, start.y + 1.0f),
        ImVec2(start.x + 2.0f, ImGui::GetItemRectMax().y - 1.0f),
        fade(pal.warning, 0.75f), 1.0f);
}

void colorText(ImU32 color, const char* fmt, ...)
{
    pushFont(FontSize::hint);
    va_list args; va_start(args, fmt);
    formatted(color, fmt, args);
    va_end(args);
    popFont();
}

void infoTip(const char* id, const char* text)
{
    if (!text)
        return;
    // The hit box is deliberately larger than the drawn glyph: the icon stays
    // small and unobtrusive while remaining easy to hover.
    ImGui::SameLine(0.0f, 4.0f);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    ImGui::InvisibleButton("info", ImVec2(Metric::infoHitBox, Metric::infoHitBox));
    ImGui::PopID();
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 center(start.x + Metric::infoHitBox * 0.5f, start.y + Metric::infoHitBox * 0.5f);
    icon::draw(ImGui::GetWindowDrawList(), icon::Info, center, Metric::infoGlyph,
               hovered ? pal.accentBright : pal.textSecondary, 1.3f);
    if (hovered)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f, 0.0f), ImVec2(330.0f, 1000.0f));
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 300.0f);
        pushFont(FontSize::hint);
        ImGui::TextWrapped("%s", text);
        popFont();
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// ---------------------------------------------------------------------------
// Surfaces
// ---------------------------------------------------------------------------
void beginCard(const char* id, float height)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(pal.card));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pal.border));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Metric::cardRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(13, 11));

    ImGuiChildFlags flags = ImGuiChildFlags_Borders;
    if (height <= 0.0f)
        flags |= ImGuiChildFlags_AutoResizeY;
    // NoScrollWithMouse forwards the wheel to the page behind the card. Do not
    // pair it with NoScrollbar: Dear ImGui disables forwarding when both are set.
    ImGui::BeginChild(id, ImVec2(0.0f, height), flags, ImGuiWindowFlags_NoScrollWithMouse);

    // Hairline highlight along the top edge; reads as light catching the glass.
    const ImVec2 min = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x + 10.0f, min.y + 1.0f),
                                        ImVec2(min.x + ImGui::GetWindowWidth() - 10.0f, min.y + 1.0f),
                                        IM_COL32(255, 255, 255, 12), 1.0f);
}

void endCard()
{
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

namespace
{

// Shared drawing for the icon + tracked title line at the top of a card,
// followed by a hairline rule that separates the header from the content.
void cardHeaderLine(const char* id, icon::Id glyph, const char* title, const char* help, bool rule)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float x = start.x;

    if (glyph != icon::None)
    {
        const ImVec2 boxMin(x, start.y - 1.0f);
        const ImVec2 boxMax(x + 20.0f, start.y + 19.0f);
        dl->AddRectFilled(boxMin, boxMax, pal.cardHi, 5.0f);
        dl->AddRect(boxMin, boxMax, pal.border, 5.0f);
        icon::draw(dl, glyph, ImVec2((boxMin.x + boxMax.x) * 0.5f, (boxMin.y + boxMax.y) * 0.5f),
                   12.0f, pal.textSecondary, 1.35f);
        x += 27.0f;
    }

    ImGui::SetCursorScreenPos(ImVec2(x, start.y + 2.0f));
    trackedText(title, FontSize::cardTitle, pal.text, 1.25f);
    if (help)
        infoTip(id, help);

    if (rule)
        dl->AddLine(ImVec2(start.x, start.y + 24.0f), ImVec2(start.x + width, start.y + 24.0f),
                    pal.border);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + (rule ? 30.0f : 23.0f)));
}

} // namespace

void cardHeader(const char* id, icon::Id glyph, const char* title,
                const char* subtitle, const char* help)
{
    cardHeaderLine(id, glyph, title, help, subtitle == nullptr);
    if (subtitle)
    {
        pushFont(FontSize::hint);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.textSecondary));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(subtitle);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        popFont();
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }
}

void sectionHeader(const char* id, const char* title, const char* help)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    trackedText(title, FontSize::cardTitle, pal.text, 1.25f);
    if (help)
        infoTip(id, help);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 21.0f));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
}

void pageHeader(const char* title, const char* subtitle)
{
    trackedText(title, FontSize::pageTitle, pal.text, 2.2f);
    if (subtitle && subtitle[0])
    {
        pushFont(FontSize::hint);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.textSecondary));
        ImGui::TextUnformatted(subtitle);
        ImGui::PopStyleColor();
        popFont();
    }
}

bool subTabs(const char* id, const char* const* labels, int count, int* value)
{
    if (count <= 0)
        return false;

    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 27.0f;
    constexpr float kPadding = 11.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Baseline the tabs sit on; the active marker rides along it.
    dl->AddLine(ImVec2(start.x, start.y + height), ImVec2(start.x + width, start.y + height),
                pal.border);

    float widths[8]{};
    const int shown = count < 8 ? count : 8;
    float x = start.x;
    for (int i = 0; i < shown; ++i)
    {
        widths[i] = trackedTextSize(labels[i], FontSize::micro, 1.2f).x + kPadding * 2.0f;
        x += widths[i];
    }

    bool changed = false;
    ImGui::PushID(id);
    x = start.x;
    for (int i = 0; i < shown; ++i)
    {
        ImGui::SetCursorScreenPos(ImVec2(x, start.y));
        ImGui::PushID(i);
        ImGui::InvisibleButton("tab", ImVec2(widths[i], height));
        hoverSound();
        if (ImGui::IsItemClicked())
        {
            if (*value != i)
                changed = true;
            *value = i;
            clickSound();
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        const bool active = i == *value;
        const ImU32 color = active ? pal.accentBright
                                   : (hovered ? pal.text : pal.textMuted);
        const ImVec2 size = trackedTextSize(labels[i], FontSize::micro, 1.2f);
        ImGui::SetCursorScreenPos(ImVec2(x + (widths[i] - size.x) * 0.5f,
                                         start.y + (height - size.y) * 0.5f - 1.0f));
        trackedText(labels[i], FontSize::micro, color, 1.2f);
        x += widths[i];
    }
    ImGui::PopID();

    // Sliding underline, animated between tabs.
    float targetX = start.x;
    for (int i = 0; i < *value && i < shown; ++i)
        targetX += widths[i];
    const float markerX = animate((std::string(id) + "##markx").c_str(), targetX, 18.0f);
    const float markerW = animate((std::string(id) + "##markw").c_str(),
                                  widths[std::clamp(*value, 0, shown - 1)], 18.0f);
    dl->AddRectFilled(ImVec2(markerX + kPadding * 0.5f, start.y + height - 2.0f),
                      ImVec2(markerX + markerW - kPadding * 0.5f, start.y + height),
                      pal.accentBright, 1.0f);

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, height + 5.0f));
    return changed;
}

void divider()
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(start.x, start.y + 3.0f),
                                        ImVec2(start.x + width, start.y + 3.0f), pal.border);
    ImGui::Dummy(ImVec2(width, 7.0f));
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------
void statusDot(ImU32 color, bool pulsing)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 center(start.x + 5.0f, start.y + 8.0f);
    if (pulsing)
    {
        const float p = pulse01();
        dl->AddCircleFilled(center, 5.0f + p * 3.5f, fade(color, 0.10f + 0.10f * p), 20);
    }
    dl->AddCircleFilled(center, 4.5f, fade(color, 0.28f), 16);
    dl->AddCircleFilled(center, 3.0f, color, 12);
    ImGui::Dummy(ImVec2(11.0f, 16.0f));
}

void statusBadge(const char* text, ImU32 color, bool pulsing)
{
    const ImVec2 size = trackedTextSize(text, FontSize::micro, 0.9f);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float height = 19.0f;
    const float width = size.x + 27.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), fade(color, 0.12f), 9.5f);
    dl->AddRect(start, ImVec2(start.x + width, start.y + height), fade(color, 0.35f), 9.5f);

    const ImVec2 dot(start.x + 10.0f, start.y + height * 0.5f);
    if (pulsing)
        dl->AddCircleFilled(dot, 3.0f + pulse01() * 2.5f, fade(color, 0.20f), 16);
    dl->AddCircleFilled(dot, 2.7f, color, 12);

    ImGui::SetCursorScreenPos(ImVec2(start.x + 18.0f, start.y + (height - size.y) * 0.5f));
    trackedText(text, FontSize::micro, color, 0.9f);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y));
    ImGui::Dummy(ImVec2(width, height));
}

void telemetryStrip(const char* const* labels, const char* const* values, int count)
{
    if (count <= 0)
        return;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 42.0f;
    const float cell = width / static_cast<float>(count);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), pal.cardHi, 8.0f);
    dl->AddRect(start, ImVec2(start.x + width, start.y + height), pal.border, 8.0f);

    for (int i = 0; i < count; ++i)
    {
        const float x = start.x + cell * static_cast<float>(i);
        if (i > 0)
            dl->AddLine(ImVec2(x, start.y + 8.0f), ImVec2(x, start.y + height - 8.0f), pal.border);

        ImGui::SetCursorScreenPos(ImVec2(x + 10.0f, start.y + 7.0f));
        trackedText(labels[i], FontSize::micro, pal.textMuted, 0.8f);
        ImGui::SetCursorScreenPos(ImVec2(x + 10.0f, start.y + 21.0f));
        pushFont(FontSize::hint, true);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.text));
        ImGui::TextUnformatted(values[i]);
        ImGui::PopStyleColor();
        popFont();
    }

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, height));
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------
bool toggle(const char* id, bool* value, ImU32 accent)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(Metric::toggleWidth, Metric::toggleHeight);
    ImGui::PushID(id);
    ImGui::InvisibleButton("toggle", size);
    ImGui::PopID();
    const bool clicked = ImGui::IsItemClicked();
    hoverSound();
    if (clicked)
    {
        *value = !*value;
        clickSound();
    }
    const bool hovered = ImGui::IsItemHovered();

    const float t = animate(ImGui::GetItemID(), *value ? 1.0f : 0.0f, 18.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    const float radius = size.y * 0.5f;

    if (t > 0.02f)
        dl->AddRectFilled(ImVec2(pos.x - 2.0f, pos.y - 2.0f), ImVec2(max.x + 2.0f, max.y + 2.0f),
                          fade(accent, 0.16f * t), radius + 2.0f);
    dl->AddRectFilled(pos, max, mix(pal.track, accent, t), radius);
    dl->AddRect(pos, max, mix(pal.border, fade(accent, 0.6f), t), radius);
    if (hovered && t < 0.5f)
        dl->AddRect(pos, max, pal.borderStrong, radius);

    const float knobX = pos.x + radius + t * (size.x - size.y);
    dl->AddCircleFilled(ImVec2(knobX, pos.y + radius), radius - 3.0f,
                        mix(IM_COL32(196, 203, 224, 255), IM_COL32(255, 255, 255, 255), t), 20);
    return clicked;
}

bool toggleRow(const char* id, const char* label, const char* hint, bool* value, ImU32 accent)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const float textWidth = std::max(70.0f, available - Metric::toggleWidth - 14.0f);

    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(start.x + textWidth);
    pushFont(FontSize::body);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.text));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    popFont();
    if (hint)
    {
        pushFont(FontSize::hint);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.textSecondary));
        ImGui::TextWrapped("%s", hint);
        ImGui::PopStyleColor();
        popFont();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float textBottom = ImGui::GetItemRectMax().y;

    ImGui::SetCursorScreenPos(ImVec2(start.x + available - Metric::toggleWidth,
                                     start.y + (hint ? 4.0f : 0.0f)));
    const bool changed = toggle(id, value, accent);

    ImGui::SetCursorScreenPos(ImVec2(start.x, std::max(textBottom, start.y + Metric::toggleHeight)));
    ImGui::Dummy(ImVec2(available, 3.0f));
    return changed;
}

namespace
{

// Shared slider body: filled track, glowing knob, drag + click-to-jump.
// Returns the 0..1 position and reports whether the user moved it.
bool sliderTrack(float width, float* normalized)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float height = 20.0f;
    ImGui::InvisibleButton("track", ImVec2(width, height));
    hoverSound();

    const bool active = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    bool changed = false;
    if (active && width > 1.0f)
    {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - start.x) / width, 0.0f, 1.0f);
        if (std::fabs(t - *normalized) > 0.0001f)
        {
            *normalized = t;
            changed = true;
        }
    }

    const float glow = animate(ImGui::GetItemID(), (hovered || active) ? 1.0f : 0.0f, 14.0f);
    const float centerY = start.y + height * 0.5f;
    const float knobX = start.x + std::clamp(*normalized, 0.0f, 1.0f) * width;
    const float half = Metric::sliderTrack * 0.5f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(start.x, centerY - half), ImVec2(start.x + width, centerY + half),
                      pal.track, half);
    if (knobX > start.x + 1.0f)
    {
        dl->AddRectFilled(ImVec2(start.x, centerY - half), ImVec2(knobX, centerY + half),
                          mix(pal.accent, pal.accentBright, glow), half);
        dl->AddRectFilled(ImVec2(start.x, centerY - half - 1.0f), ImVec2(knobX, centerY + half + 1.0f),
                          fade(pal.accent, 0.20f * glow), half + 1.0f);
    }
    const float knobRadius = Metric::sliderKnob + glow * 0.8f;
    dl->AddCircleFilled(ImVec2(knobX, centerY), knobRadius + 3.0f * glow,
                        fade(pal.accent, 0.22f * glow), 20);
    dl->AddCircleFilled(ImVec2(knobX, centerY), knobRadius, IM_COL32(255, 255, 255, 255), 20);
    dl->AddCircle(ImVec2(knobX, centerY), knobRadius, fade(pal.accentBright, 0.9f), 20, 1.6f);
    return changed;
}

// Label + slider + editable numeric field, laid out on one row.
struct SliderRow
{
    ImVec2 start;
    float available;
    float trackWidth;
    float numberX;
};

SliderRow beginSliderRow(const char* id, const char* label, const char* help)
{
    SliderRow row{};
    row.start = ImGui::GetCursorScreenPos();
    row.available = ImGui::GetContentRegionAvail().x;

    // Labels share a column so every value box lines up down the card.
    const float labelWidth = std::clamp(row.available * 0.38f, 104.0f, 168.0f);
    row.trackWidth = std::max(48.0f, row.available - labelWidth - Metric::valueWidth - 14.0f);
    row.numberX = row.start.x + row.available - Metric::valueWidth;

    ImGui::SetCursorScreenPos(ImVec2(row.start.x, row.start.y + 3.0f));
    pushFont(FontSize::body);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.text));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    popFont();
    if (help)
        infoTip(id, help);

    ImGui::SetCursorScreenPos(ImVec2(row.start.x + labelWidth, row.start.y + 1.0f));
    return row;
}

void endSliderRow(const SliderRow& row)
{
    ImGui::SetCursorScreenPos(ImVec2(row.start.x, row.start.y + Metric::sliderRow));
    ImGui::Dummy(ImVec2(row.available, 1.0f));
}

void pushNumberStyle()
{
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(pal.cardHi));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::ColorConvertU32ToFloat4(pal.cardHover));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImGui::ColorConvertU32ToFloat4(pal.cardHover));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pal.border));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.accentBright));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8, 4));
}

void popNumberStyle()
{
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(5);
}

} // namespace

bool sliderInt(const char* id, const char* label, int* value, int low, int high, const char* help)
{
    ImGui::PushID(id);
    const SliderRow row = beginSliderRow("help", label, help);

    const float span = static_cast<float>(high - low);
    float normalized = span > 0.0f ? static_cast<float>(*value - low) / span : 0.0f;
    bool changed = false;
    if (sliderTrack(row.trackWidth, &normalized))
    {
        const int next = low + static_cast<int>(std::lround(normalized * span));
        if (next != *value)
        {
            *value = std::clamp(next, low, high);
            changed = true;
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(row.numberX, row.start.y + 1.0f));
    pushNumberStyle();
    ImGui::SetNextItemWidth(Metric::valueWidth);
    const bool typed = ImGui::InputInt("##value", value, 0, 0, ImGuiInputTextFlags_CharsDecimal);
    if (typed)
        *value = std::clamp(*value, low, high);
    popNumberStyle();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click, Ctrl+A, then type a value (%d to %d)", low, high);
    changed |= typed;

    endSliderRow(row);
    ImGui::PopID();
    return changed;
}

bool sliderFloat(const char* id, const char* label, float* value, float low, float high,
                 const char* help, const char* format)
{
    ImGui::PushID(id);
    const SliderRow row = beginSliderRow("help", label, help);

    const float span = high - low;
    float normalized = span > 0.0f ? (*value - low) / span : 0.0f;
    bool changed = false;
    if (sliderTrack(row.trackWidth, &normalized))
    {
        *value = std::clamp(low + normalized * span, low, high);
        changed = true;
    }

    ImGui::SetCursorScreenPos(ImVec2(row.numberX, row.start.y + 1.0f));
    pushNumberStyle();
    ImGui::SetNextItemWidth(Metric::valueWidth);
    const bool typed = ImGui::InputFloat("##value", value, 0.0f, 0.0f, format,
                                         ImGuiInputTextFlags_CharsDecimal |
                                         ImGuiInputTextFlags_CharsScientific);
    if (typed)
        *value = std::clamp(*value, low, high);
    popNumberStyle();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click, Ctrl+A, then type a value (%.2f to %.2f)", low, high);
    changed |= typed;

    endSliderRow(row);
    ImGui::PopID();
    return changed;
}

bool button(const char* id, const char* label, const ImVec2& size, ButtonKind kind, icon::Id glyph)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImVec2 actual = size;
    if (actual.x <= 0.0f)
        actual.x = std::max(1.0f, ImGui::GetContentRegionAvail().x + actual.x);
    if (actual.y <= 0.0f)
        actual.y = Metric::buttonHeight;

    ImGui::PushID(id);
    ImGui::InvisibleButton("button", actual);
    ImGui::PopID();
    const bool pressed = ImGui::IsItemClicked();
    hoverSound();
    if (pressed)
        clickSound();
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    const float hover = animate(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);
    // Press feedback: the surface sinks by a pixel and dims briefly.
    const float sink = held ? 1.0f : 0.0f;
    const ImVec2 min(start.x, start.y + sink);
    const ImVec2 max(start.x + actual.x, start.y + actual.y);
    const float rounding = 8.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 fill = pal.cardHi;
    ImU32 border = pal.border;
    ImU32 text = pal.text;

    switch (kind)
    {
        case ButtonKind::Primary:
            if (hover > 0.02f)
                glowRect(dl, min, max, fade(pal.accent, hover), rounding);
            fill = mix(pal.accent, pal.accentBright, hover);
            border = fade(pal.accentBright, 0.55f);
            text = IM_COL32(255, 255, 255, 255);
            break;
        case ButtonKind::Secondary:
            fill = mix(pal.cardHi, pal.cardHover, hover);
            border = mix(pal.border, fade(pal.accent, 0.55f), hover);
            text = mix(pal.text, pal.accentBright, hover * 0.55f);
            break;
        case ButtonKind::Ghost:
            fill = fade(pal.cardHover, hover);
            border = fade(pal.border, hover);
            text = mix(pal.textSecondary, pal.text, hover);
            break;
        case ButtonKind::Danger:
            fill = mix(pal.cardHi, fade(pal.danger, 0.22f), hover);
            border = mix(pal.border, fade(pal.danger, 0.7f), hover);
            text = mix(pal.textSecondary, pal.danger, hover);
            break;
    }
    if (held)
        fill = mix(fill, IM_COL32(0, 0, 0, 255), 0.14f);

    dl->AddRectFilled(min, max, fill, rounding);
    if (kind == ButtonKind::Primary)
        dl->AddLine(ImVec2(min.x + rounding, min.y + 1.0f), ImVec2(max.x - rounding, min.y + 1.0f),
                    IM_COL32(255, 255, 255, 46), 1.0f);
    dl->AddRect(min, max, border, rounding);

    // Icon + tracked caption, centred as one block.
    const bool hasLabel = label && label[0];
    const float iconSize = glyph != icon::None ? 14.0f : 0.0f;
    const float gap = (glyph != icon::None && hasLabel) ? 8.0f : 0.0f;
    const ImVec2 caption = hasLabel ? trackedTextSize(label, FontSize::hint, 1.1f)
                                    : ImVec2(0.0f, 0.0f);
    const float blockWidth = iconSize + gap + caption.x;
    float cursorX = min.x + (actual.x - blockWidth) * 0.5f;
    const float centerY = (min.y + max.y) * 0.5f;
    if (glyph != icon::None)
    {
        icon::draw(dl, glyph, ImVec2(cursorX + iconSize * 0.5f, centerY), iconSize, text, 1.5f);
        cursorX += iconSize + gap;
    }
    if (hasLabel)
    {
        ImGui::SetCursorScreenPos(ImVec2(cursorX, centerY - caption.y * 0.5f));
        trackedText(label, FontSize::hint, text, 1.1f);
    }

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(actual);
    return pressed;
}

bool segmented(const char* id, const char* const* labels, int count, int* value, float height)
{
    if (count <= 0)
        return false;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float segment = width / static_cast<float>(count);
    const float rounding = 8.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), pal.cardHi, rounding);
    dl->AddRect(start, ImVec2(start.x + width, start.y + height), pal.border, rounding);

    // Sliding highlight behind the active segment.
    const float target = static_cast<float>(std::clamp(*value, 0, count - 1));
    const float position = animate((std::string(id) + "##seg").c_str(), target, 17.0f);
    const ImVec2 hlMin(start.x + position * segment + 3.0f, start.y + 3.0f);
    const ImVec2 hlMax(hlMin.x + segment - 6.0f, start.y + height - 3.0f);
    dl->AddRectFilled(hlMin, hlMax, pal.accentSoft, rounding - 2.0f);
    dl->AddRect(hlMin, hlMax, fade(pal.accent, 0.75f), rounding - 2.0f);

    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < count; ++i)
    {
        const float x = start.x + segment * static_cast<float>(i);
        ImGui::SetCursorScreenPos(ImVec2(x, start.y));
        ImGui::PushID(i);
        ImGui::InvisibleButton("segment", ImVec2(segment, height));
        hoverSound();
        if (ImGui::IsItemClicked())
        {
            if (*value != i)
                changed = true;
            *value = i;
            clickSound();
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        const bool active = i == *value;
        const ImU32 text = active ? pal.text : (hovered ? pal.textSecondary : pal.textMuted);
        const ImVec2 size = trackedTextSize(labels[i], FontSize::hint, 1.2f);
        ImGui::SetCursorScreenPos(ImVec2(x + (segment - size.x) * 0.5f,
                                         start.y + (height - size.y) * 0.5f));
        trackedText(labels[i], FontSize::hint, text, 1.2f);
    }
    ImGui::PopID();

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, height));
    return changed;
}

namespace
{

void pushSelectStyle()
{
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(pal.cardHi));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::ColorConvertU32ToFloat4(pal.cardHover));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImGui::ColorConvertU32ToFloat4(pal.cardHover));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pal.border));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(pal.cardHi));
    ImGui::PushStyleColor(ImGuiCol_Header, ImGui::ColorConvertU32ToFloat4(pal.accentSoft));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::ColorConvertU32ToFloat4(pal.cardHover));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 7));
}

void popSelectStyle()
{
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(7);
}

// Chevron drawn over the combo frame, replacing ImGui's default arrow button.
void selectChevron()
{
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const ImVec2 center(max.x - 13.0f, (min.y + max.y) * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 color = ImGui::IsItemHovered() ? pal.text : pal.textMuted;
    dl->AddLine(ImVec2(center.x - 4.0f, center.y - 1.5f), ImVec2(center.x, center.y + 2.5f), color, 1.6f);
    dl->AddLine(ImVec2(center.x + 4.0f, center.y - 1.5f), ImVec2(center.x, center.y + 2.5f), color, 1.6f);
}

} // namespace

bool select(const char* id, int* value, const char* const* items, int count)
{
    pushSelectStyle();
    ImGui::SetNextItemWidth(-1.0f);
    bool changed = false;
    const char* preview = (*value >= 0 && *value < count) ? items[*value] : "";
    ImGui::PushID(id);
    if (ImGui::BeginCombo("##combo", preview, ImGuiComboFlags_NoArrowButton))
    {
        for (int i = 0; i < count; ++i)
        {
            const bool selected = i == *value;
            ImGui::PushID(i);
            if (ImGui::Selectable(items[i], selected))
            {
                if (*value != i)
                    changed = true;
                *value = i;
                clickSound();
            }
            if (selected)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    selectChevron();
    popSelectStyle();
    return changed;
}

bool beginSelect(const char* id, const char* preview)
{
    pushSelectStyle();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::PushID(id);
    const bool open = ImGui::BeginCombo("##combo", preview, ImGuiComboFlags_NoArrowButton);
    if (!open)
    {
        ImGui::PopID();
        selectChevron();
        popSelectStyle();
    }
    return open;
}

void endSelect()
{
    ImGui::EndCombo();
    ImGui::PopID();
    selectChevron();
    popSelectStyle();
}

bool colorSwatch(const char* id, const char* label, uint32_t* argb)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const float swatch = 23.0f;

    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 4.0f));
    pushFont(FontSize::hint);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(pal.textSecondary));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    popFont();

    float rgb[3] = {
        static_cast<float>((*argb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((*argb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(*argb & 0xFF) / 255.0f,
    };

    ImGui::SetCursorScreenPos(ImVec2(start.x + available - swatch, start.y));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pal.borderStrong));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(pal.cardHi));
    ImGui::PushID(id);
    const bool changed = ImGui::ColorEdit3("##swatch", rgb,
                                           ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel |
                                           ImGuiColorEditFlags_NoTooltip);
    ImGui::PopID();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    if (ImGui::IsItemHovered())
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                            pal.accentBright, 6.0f, 0, 1.5f);
    if (changed)
    {
        const auto channel = [](float v) {
            return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
        };
        *argb = 0xFF000000u | (channel(rgb[0]) << 16) | (channel(rgb[1]) << 8) | channel(rgb[2]);
    }

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(available, swatch + 2.0f));
    return changed;
}

bool navItem(const char* id, const char* label, icon::Id glyph, bool active,
             float width, float height)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    ImGui::InvisibleButton("nav", ImVec2(width, height));
    ImGui::PopID();
    const bool pressed = ImGui::IsItemClicked();
    hoverSound();
    if (pressed)
        clickSound();
    const bool hovered = ImGui::IsItemHovered();

    const ImGuiID itemId = ImGui::GetItemID();
    const float on = animate(itemId, active ? 1.0f : 0.0f, 15.0f);
    const float hover = animate(itemId + 1u, (hovered && !active) ? 1.0f : 0.0f, 15.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min(start.x + 5.0f, start.y + 2.0f);
    const ImVec2 max(start.x + width - 5.0f, start.y + height - 2.0f);
    if (on > 0.02f || hover > 0.02f)
    {
        dl->AddRectFilled(min, max, fade(pal.accent, 0.17f * on + 0.07f * hover), 9.0f);
        dl->AddRect(min, max, fade(pal.accent, 0.36f * on), 9.0f);
    }
    // Thin indicator riding the left edge of the rail.
    if (on > 0.02f)
    {
        const float bar = (max.y - min.y) * 0.52f * on;
        const float centerY = (min.y + max.y) * 0.5f;
        dl->AddRectFilled(ImVec2(start.x - 1.0f, centerY - bar * 0.5f),
                          ImVec2(start.x + 2.0f, centerY + bar * 0.5f),
                          pal.accentBright, 1.5f);
        dl->AddRectFilled(ImVec2(start.x - 3.0f, centerY - bar * 0.5f),
                          ImVec2(start.x + 4.0f, centerY + bar * 0.5f),
                          fade(pal.accent, 0.22f), 3.0f);
    }

    const ImU32 tint = mix(mix(pal.textMuted, pal.textSecondary, hover), pal.accentBright, on);
    icon::draw(dl, glyph, ImVec2(start.x + width * 0.5f, start.y + height * 0.37f), 20.0f, tint, 1.6f);

    const ImVec2 caption = trackedTextSize(label, FontSize::micro, 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(start.x + (width - caption.x) * 0.5f,
                                     start.y + height * 0.63f));
    trackedText(label, FontSize::micro, tint, 1.0f);

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, height));
    return pressed;
}

} // namespace ui
} // namespace ua

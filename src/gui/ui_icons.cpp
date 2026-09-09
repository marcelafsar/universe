#include "gui/ui_icons.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ua
{
namespace ui
{
namespace icon
{

namespace
{

// The public imgui.h does not export a pi constant (IM_PI is internal).
constexpr float kPi = 3.14159265358979323846f;

// ---------------------------------------------------------------------------
// Universe mark geometry. Shared by the vector renderer and the icon
// rasteriser so both produce the identical mark. Units are multiples of the
// ring centre-line radius.
// ---------------------------------------------------------------------------
constexpr float kRingThickness = 0.30f;  // ring stroke
constexpr float kOrbitA        = 1.21f;  // orbit semi-major
constexpr float kOrbitB        = 0.275f; // orbit semi-minor
constexpr float kOrbitStroke   = 0.085f;
constexpr float kOrbitRotation = -0.52f; // radians, rises to the right
constexpr float kSparkDistance = 1.19f;
constexpr float kSparkAngle    = -0.60f;
constexpr float kSparkRadius   = 0.30f;
// Half-extent of the whole mark, so callers can size a box around it.
constexpr float kMarkExtent    = 1.32f;

ImU32 lerpColor(ImU32 a, ImU32 b, float t)
{
    const ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a);
    const ImVec4 cb = ImGui::ColorConvertU32ToFloat4(b);
    t = std::clamp(t, 0.0f, 1.0f);
    return ImGui::GetColorU32(ImVec4(ca.x + (cb.x - ca.x) * t,
                                     ca.y + (cb.y - ca.y) * t,
                                     ca.z + (cb.z - ca.z) * t,
                                     ca.w + (cb.w - ca.w) * t));
}

ImU32 scaleAlpha(ImU32 color, float factor)
{
    const float a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(factor, 0.0f, 4.0f);
    return (color & ~(0xFFu << IM_COL32_A_SHIFT)) |
           (static_cast<ImU32>(std::clamp(a, 0.0f, 255.0f)) << IM_COL32_A_SHIFT);
}

// Ring brightness ramp: lit from the upper left, deepening to the lower right.
float ringLight(float theta)
{
    constexpr float peak = 3.93f; // ~225 degrees in screen space (up-left)
    return 0.5f + 0.5f * std::cos(theta - peak);
}

void starPoints(ImVec2 center, float radius, ImVec2* out)
{
    // Four-point spark: long points on the axes, short points between them.
    for (int i = 0; i < 8; ++i)
    {
        const float a = -kPi * 0.5f + static_cast<float>(i) * (kPi * 0.25f);
        const float r = (i % 2 == 0) ? radius : radius * 0.20f;
        out[i] = ImVec2(center.x + std::cos(a) * r, center.y + std::sin(a) * r);
    }
}

} // namespace

void drawLogo(ImDrawList* dl, ImVec2 center, float radius, ImU32 accent,
              ImU32 accentBright, float alpha, bool glow)
{
    if (!dl || radius <= 1.0f)
        return;

    const float R = radius / kMarkExtent;          // ring centre-line radius
    const float ringStroke = std::max(1.2f, R * kRingThickness);
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    const ImU32 highlight = lerpColor(accentBright, white, 0.62f);

    // Violet halo. Skipped on very small marks where it only muddies pixels.
    if (glow && R > 6.0f)
    {
        for (int i = 4; i >= 1; --i)
        {
            const float spread = ringStroke + static_cast<float>(i) * R * 0.16f;
            dl->AddCircle(center, R, scaleAlpha(accent, alpha * 0.052f * static_cast<float>(i)),
                          64, spread);
        }
    }

    // Ring. The lit gradient is built from overlapping arc slices, but those
    // overlaps double-blend once the mark is translucent, so a faded mark
    // (the page watermark) gets a single flat stroke instead.
    if (alpha < 0.25f)
    {
        dl->AddCircle(center, R, scaleAlpha(lerpColor(accent, highlight, 0.5f), alpha),
                      64, ringStroke);
    }
    else
    {
        const int slices = R > 14.0f ? 32 : 16;
        const float step = kPi * 2.0f / static_cast<float>(slices);
        for (int i = 0; i < slices; ++i)
        {
            const float a0 = static_cast<float>(i) * step;
            const float mid = a0 + step * 0.5f;
            dl->PathArcTo(center, R, a0 - step * 0.18f, a0 + step * 1.18f,
                          std::max(3, 48 / slices));
            dl->PathStroke(scaleAlpha(lerpColor(accent, highlight, ringLight(mid)), alpha),
                           0, ringStroke);
        }
    }

    // Orbit band crossing in front of the ring.
    const ImVec2 orbitRadius(R * kOrbitA, R * kOrbitB);
    const float orbitStroke = std::max(1.0f, R * kOrbitStroke);
    if (R > 6.0f)
        dl->AddEllipse(center, orbitRadius, scaleAlpha(accentBright, alpha * 0.35f),
                       kOrbitRotation, 64, orbitStroke * 2.6f);
    dl->AddEllipse(center, orbitRadius, scaleAlpha(lerpColor(highlight, white, 0.5f), alpha),
                   kOrbitRotation, 64, orbitStroke);

    // Corner spark.
    if (R > 5.0f)
    {
        const ImVec2 sparkCenter(center.x + std::cos(kSparkAngle) * R * kSparkDistance,
                                 center.y + std::sin(kSparkAngle) * R * kSparkDistance);
        const float sparkRadius = R * kSparkRadius;
        if (glow)
            dl->AddCircleFilled(sparkCenter, sparkRadius * 0.85f,
                                scaleAlpha(accentBright, alpha * 0.18f), 16);
        ImVec2 points[8];
        starPoints(sparkCenter, sparkRadius, points);
        dl->AddConvexPolyFilled(points, 8, scaleAlpha(white, alpha));
    }
}

// ---------------------------------------------------------------------------
// Glyphs
// ---------------------------------------------------------------------------
void draw(ImDrawList* dl, Id id, ImVec2 center, float size, ImU32 color, float thickness)
{
    if (!dl || id == None || size <= 0.0f)
        return;

    const float h = size * 0.5f;
    const auto P = [&](float x, float y) { return ImVec2(center.x + x * h, center.y + y * h); };
    const auto line = [&](float x0, float y0, float x1, float y1) {
        dl->AddLine(P(x0, y0), P(x1, y1), color, thickness);
    };
    const auto rect = [&](float x0, float y0, float x1, float y1, float rounding) {
        dl->AddRect(P(x0, y0), P(x1, y1), color, rounding * h, 0, thickness);
    };

    switch (id)
    {
        case Aim:
            dl->AddCircle(center, h * 0.72f, color, 24, thickness);
            line(0.0f, -1.0f, 0.0f, -0.62f);
            line(0.0f, 0.62f, 0.0f, 1.0f);
            line(-1.0f, 0.0f, -0.62f, 0.0f);
            line(0.62f, 0.0f, 1.0f, 0.0f);
            dl->AddCircleFilled(center, std::max(1.0f, h * 0.16f), color, 10);
            break;

        case Trigger:
            dl->AddCircle(center, h * 0.86f, color, 24, thickness);
            dl->AddCircle(center, h * 0.34f, color, 16, thickness);
            dl->AddCircleFilled(center, std::max(1.0f, h * 0.13f), color, 8);
            break;

        case Eye:
            dl->PathLineTo(P(-1.0f, 0.0f));
            dl->PathBezierQuadraticCurveTo(P(0.0f, -0.92f), P(1.0f, 0.0f), 16);
            dl->PathBezierQuadraticCurveTo(P(0.0f, 0.92f), P(-1.0f, 0.0f), 16);
            dl->PathStroke(color, ImDrawFlags_Closed, thickness);
            dl->AddCircle(center, h * 0.34f, color, 16, thickness);
            break;

        case Gear:
        {
            // Teeth meet the body so the glyph reads as a cog rather than a sun.
            dl->AddCircle(center, h * 0.66f, color, 24, thickness);
            dl->AddCircle(center, h * 0.26f, color, 14, thickness);
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * kPi * 0.25f;
                const float c = std::cos(a);
                const float s = std::sin(a);
                dl->AddLine(ImVec2(center.x + c * h * 0.58f, center.y + s * h * 0.58f),
                            ImVec2(center.x + c * h * 0.98f, center.y + s * h * 0.98f),
                            color, thickness * 1.5f);
            }
            break;
        }

        case Capture:
            rect(-0.95f, -0.85f, 0.95f, 0.85f, 0.28f);
            line(-0.95f, -0.25f, 0.95f, -0.25f);
            line(-0.95f, 0.3f, 0.95f, 0.3f);
            break;

        case Model:
            dl->PathLineTo(P(0.0f, -0.95f));
            dl->PathLineTo(P(0.9f, -0.45f));
            dl->PathLineTo(P(0.9f, 0.45f));
            dl->PathLineTo(P(0.0f, 0.95f));
            dl->PathLineTo(P(-0.9f, 0.45f));
            dl->PathLineTo(P(-0.9f, -0.45f));
            dl->PathStroke(color, ImDrawFlags_Closed, thickness);
            line(0.0f, -0.95f, 0.0f, 0.0f);
            line(0.0f, 0.0f, 0.9f, 0.45f);
            line(0.0f, 0.0f, -0.9f, 0.45f);
            break;

        case Display:
            rect(-0.95f, -0.8f, 0.95f, 0.45f, 0.2f);
            line(-0.4f, 0.9f, 0.4f, 0.9f);
            line(0.0f, 0.45f, 0.0f, 0.9f);
            break;

        case Mouse:
            rect(-0.6f, -0.95f, 0.6f, 0.95f, 0.6f);
            line(0.0f, -0.6f, 0.0f, -0.15f);
            break;

        case Palette:
            dl->AddCircle(center, h * 0.9f, color, 24, thickness);
            dl->AddCircleFilled(P(-0.36f, -0.3f), std::max(1.0f, h * 0.17f), color, 10);
            dl->AddCircleFilled(P(0.3f, -0.36f), std::max(1.0f, h * 0.17f), color, 10);
            dl->AddCircleFilled(P(0.36f, 0.32f), std::max(1.0f, h * 0.17f), color, 10);
            break;

        case Save:
            rect(-0.85f, -0.85f, 0.85f, 0.85f, 0.18f);
            line(-0.4f, -0.85f, -0.4f, -0.25f);
            line(0.4f, -0.85f, 0.4f, -0.25f);
            line(-0.4f, -0.25f, 0.4f, -0.25f);
            rect(-0.45f, 0.15f, 0.45f, 0.85f, 0.1f);
            break;

        case Reload:
            dl->PathArcTo(center, h * 0.78f, 0.6f, 5.4f, 24);
            dl->PathStroke(color, 0, thickness);
            dl->PathLineTo(P(0.42f, -0.86f));
            dl->PathLineTo(P(0.86f, -0.5f));
            dl->PathLineTo(P(0.3f, -0.28f));
            dl->PathStroke(color, 0, thickness);
            break;

        case Exit:
            line(-0.9f, -0.9f, -0.9f, 0.9f);
            line(-0.9f, -0.9f, 0.1f, -0.9f);
            line(-0.9f, 0.9f, 0.1f, 0.9f);
            line(-0.15f, 0.0f, 0.9f, 0.0f);
            line(0.45f, -0.42f, 0.9f, 0.0f);
            line(0.45f, 0.42f, 0.9f, 0.0f);
            break;

        case Info:
            dl->AddCircle(center, h * 0.92f, color, 20, thickness);
            dl->AddCircleFilled(P(0.0f, -0.42f), std::max(1.0f, h * 0.12f), color, 8);
            line(0.0f, -0.05f, 0.0f, 0.5f);
            break;

        case Window:
            rect(-0.95f, -0.8f, 0.95f, 0.8f, 0.2f);
            line(-0.95f, -0.35f, 0.95f, -0.35f);
            break;

        case Bolt:
            dl->PathLineTo(P(0.25f, -0.95f));
            dl->PathLineTo(P(-0.55f, 0.1f));
            dl->PathLineTo(P(0.0f, 0.1f));
            dl->PathLineTo(P(-0.25f, 0.95f));
            dl->PathLineTo(P(0.55f, -0.1f));
            dl->PathLineTo(P(0.0f, -0.1f));
            dl->PathStroke(color, ImDrawFlags_Closed, thickness);
            break;

        case Lock:
            rect(-0.75f, -0.05f, 0.75f, 0.85f, 0.25f);
            dl->PathArcTo(P(0.0f, -0.05f), h * 0.45f, kPi, kPi * 2.0f, 16);
            dl->PathStroke(color, 0, thickness);
            break;

        case Minimize:
            line(-0.75f, 0.0f, 0.75f, 0.0f);
            break;

        case Close:
            line(-0.7f, -0.7f, 0.7f, 0.7f);
            line(0.7f, -0.7f, -0.7f, 0.7f);
            break;

        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Win32 icon rasteriser: coverage-sampled signed distance fields so the mark
// stays legible down to 16x16.
// ---------------------------------------------------------------------------
namespace
{

struct Rgba
{
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
};

void over(Rgba& dst, float r, float g, float b, float a)
{
    if (a <= 0.0f)
        return;
    a = std::clamp(a, 0.0f, 1.0f);
    dst.r = r * a + dst.r * (1.0f - a);
    dst.g = g * a + dst.g * (1.0f - a);
    dst.b = b * a + dst.b * (1.0f - a);
    dst.a = a + dst.a * (1.0f - a);
}

// Coverage of a stroke of half-width "half" centred on the given signed distance.
float coverage(float distance, float half, float feather)
{
    return std::clamp((half - std::fabs(distance)) / feather + 0.5f, 0.0f, 1.0f);
}

bool insidePolygon(const ImVec2* points, int count, float x, float y)
{
    bool inside = false;
    for (int i = 0, j = count - 1; i < count; j = i++)
    {
        if ((points[i].y > y) != (points[j].y > y))
        {
            const float t = (y - points[i].y) / (points[j].y - points[i].y);
            if (x < points[i].x + t * (points[j].x - points[i].x))
                inside = !inside;
        }
    }
    return inside;
}

} // namespace

// ---------------------------------------------------------------------------
// Animated deep-space backdrop
// ---------------------------------------------------------------------------
namespace
{

// Star state is kept in normalised 0..1 space and persists across frames, so
// nothing is reallocated per frame and a resize just remaps the same field.
struct Star
{
    float x, y;      // normalised position
    float speed;     // screens per second along the drift direction
    float size;      // radius in pixels
    float bright;    // 0..1
    float tint;      // 0 = white, 1 = cool violet
};

constexpr int kMaxStars = 72;
Star g_stars[kMaxStars]{};
int g_starCount = 0;

// Drift direction: bottom-left to top-right.
constexpr float kDriftX = 0.83f;
constexpr float kDriftY = -0.56f;

// Deterministic tiny PRNG; avoids pulling in <random> for a background effect.
uint32_t nextRandom(uint32_t& state)
{
    state = state * 1664525u + 1013904223u;
    return state;
}

float randomUnit(uint32_t& state)
{
    return static_cast<float>(nextRandom(state) >> 8) / 16777216.0f;
}

void seedStars(int count)
{
    uint32_t state = 0x9E3779B9u;
    for (int i = 0; i < count; ++i)
    {
        Star& star = g_stars[i];
        star.x = randomUnit(state);
        star.y = randomUnit(state);
        star.speed = 0.010f + randomUnit(state) * 0.030f;
        star.size = 0.6f + randomUnit(state) * 1.1f;
        star.bright = 0.30f + randomUnit(state) * 0.70f;
        star.tint = randomUnit(state);
    }
    g_starCount = count;
}

} // namespace

void drawStarfield(ImDrawList* dl, ImVec2 min, ImVec2 max, float dt)
{
    const float width = max.x - min.x;
    const float height = max.y - min.y;
    if (!dl || width < 8.0f || height < 8.0f)
        return;

    // Density follows the window area, bounded so small windows stay sparse
    // and large ones never turn into a screensaver.
    const int wanted = std::clamp(static_cast<int>(width * height / 2600.0f), 30, kMaxStars);
    if (g_starCount != wanted)
        seedStars(wanted);

    dt = std::clamp(dt, 0.0f, 0.05f); // ignore hitches; never rewind
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    const ImU32 violet = IM_COL32(196, 176, 255, 255);

    for (int i = 0; i < g_starCount; ++i)
    {
        Star& star = g_stars[i];
        star.x += kDriftX * star.speed * dt;
        star.y += kDriftY * star.speed * dt;
        // Wrap on every edge so the field is seamless in both axes.
        if (star.x > 1.0f) star.x -= 1.0f;
        if (star.x < 0.0f) star.x += 1.0f;
        if (star.y > 1.0f) star.y -= 1.0f;
        if (star.y < 0.0f) star.y += 1.0f;

        const ImVec2 position(min.x + star.x * width, min.y + star.y * height);
        const ImU32 color = scaleAlpha(lerpColor(white, violet, star.tint), star.bright * 0.55f);
        dl->AddCircleFilled(position, star.size, color, star.size > 1.2f ? 6 : 4);
    }
}

namespace
{

// One arc of an accretion band, written as a vertex-coloured triangle strip.
// Three rings of vertices give the band a soft radial falloff (transparent at
// the inner and outer edges, bright through the middle); a flat two-ring strip
// reads as a hard ribbon instead of glowing gas. The arc is open (aMin..aMax)
// so the near and far halves can be layered around the event horizon.
void discArc(ImDrawList* dl, ImVec2 center, ImVec2 inner, ImVec2 mid, ImVec2 outer,
             float rot, float phase, float aMin, float aMax, ImU32 lo, ImU32 hi, float alpha)
{
    constexpr int kSegments = 56;
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    const float cosR = std::cos(rot);
    const float sinR = std::sin(rot);

    dl->PrimReserve(kSegments * 12, (kSegments + 1) * 3);
    const unsigned int base = dl->_VtxCurrentIdx; // capture before any PrimWriteVtx

    for (int i = 0; i <= kSegments; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(kSegments);
        const float a = aMin + (aMax - aMin) * t;
        const float ca = std::cos(a);
        const float sa = std::sin(a);
        const auto point = [&](const ImVec2& r) {
            const float x = ca * r.x;
            const float y = sa * r.y;
            return ImVec2(center.x + x * cosR - y * sinR, center.y + x * sinR + y * cosR);
        };
        // Bright region travels around the ring; the exponent tightens it into
        // a recognisable hot spot instead of an even wash.
        const float lit = 0.5f + 0.5f * std::cos(a - phase);
        const float intensity = 0.16f + 0.84f * std::pow(lit, 1.6f);
        const ImU32 core = scaleAlpha(lerpColor(lo, hi, intensity), alpha * intensity);
        const ImU32 edge = core & ~IM_COL32_A_MASK; // same hue, zero alpha

        dl->PrimWriteVtx(point(inner), uv, edge);
        dl->PrimWriteVtx(point(mid), uv, core);
        dl->PrimWriteVtx(point(outer), uv, edge);
    }

    for (int i = 0; i < kSegments; ++i)
    {
        const unsigned int c0 = base + static_cast<unsigned int>(i) * 3u;
        const unsigned int c1 = c0 + 3u;
        // inner -> mid
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0 + 1u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1 + 1u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1 + 1u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1));
        // mid -> outer
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0 + 1u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0 + 2u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1 + 2u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c0 + 1u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1 + 2u));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(c1 + 1u));
    }
}

ImVec2 discRadius(float radius, float flatten, float scale)
{
    return ImVec2(radius * scale, radius * flatten * scale);
}

} // namespace

void drawBlackHole(ImDrawList* dl, ImVec2 center, float radius, float time,
                   ImU32 accent, ImU32 accentBright, float alpha)
{
    if (!dl || radius <= 4.0f)
        return;

    const float horizon = radius * 0.38f;
    const float phase = time * 0.30f;   // slow, steady rotation
    constexpr float kTilt = -0.30f;
    constexpr float kFlatten = 0.28f;   // disc seen nearly edge-on
    constexpr float kPi2 = kPi * 2.0f;

    struct Band { float inner, mid, outer, weight, offset; };
    static const Band bands[] = {
        { 0.62f, 0.82f, 1.02f, 1.00f, 0.0f },
        { 0.44f, 0.58f, 0.74f, 0.62f, 2.1f },
    };

    const auto sweep = [&](float aMin, float aMax) {
        for (const Band& band : bands)
            discArc(dl, center,
                    discRadius(radius, kFlatten, band.inner),
                    discRadius(radius, kFlatten, band.mid),
                    discRadius(radius, kFlatten, band.outer),
                    kTilt, phase + band.offset, aMin, aMax,
                    accent, accentBright, alpha * band.weight);
    };

    sweep(kPi, kPi2);          // far half, behind the hole

    // Event horizon: a soft dark core rather than a hard punched circle, so it
    // sits in the scene instead of reading as a UI shape.
    for (int i = 7; i >= 1; --i)
        dl->AddCircleFilled(center, horizon * (1.0f + static_cast<float>(i) * 0.075f),
                            IM_COL32(4, 5, 11, static_cast<int>(alpha * 30.0f)), 48);
    dl->AddCircleFilled(center, horizon, IM_COL32(4, 5, 11, static_cast<int>(alpha * 255.0f)), 64);
    for (int i = 3; i >= 1; --i)
        dl->AddCircle(center, horizon + static_cast<float>(i) * 1.6f,
                      scaleAlpha(accentBright, alpha * 0.09f), 64, 2.2f);
    dl->AddCircle(center, horizon, scaleAlpha(accentBright, alpha * 0.30f), 64, 1.2f);

    sweep(0.0f, kPi);          // near half, over the horizon
}

void drawSpinner(ImDrawList* dl, ImVec2 center, float radius, float time,
                 ImU32 color, float thickness)
{
    if (!dl || radius <= 1.0f)
        return;
    dl->AddCircle(center, radius, scaleAlpha(color, 0.16f), 32, thickness);
    const float head = time * 3.4f;
    // Fade the tail out along the arc rather than drawing a hard segment.
    constexpr int kSteps = 14;
    for (int i = 0; i < kSteps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(kSteps);
        const float a0 = head - t * 1.9f;
        dl->PathArcTo(center, radius, a0 - 0.16f, a0, 3);
        dl->PathStroke(scaleAlpha(color, (1.0f - t) * 0.95f), 0, thickness);
    }
}

HICON createAppIcon(int pixels)
{
    const int size = std::clamp(pixels, 8, 256);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits)
    {
        if (color) DeleteObject(color);
        return nullptr;
    }

    const float half = static_cast<float>(size) * 0.5f;
    const float R = half / (kMarkExtent + 0.06f); // ring radius with a hairline margin
    const float feather = 1.0f;

    ImVec2 spark[8];
    starPoints(ImVec2(std::cos(kSparkAngle) * R * kSparkDistance,
                      std::sin(kSparkAngle) * R * kSparkDistance),
               R * kSparkRadius, spark);

    const float cosR = std::cos(-kOrbitRotation);
    const float sinR = std::sin(-kOrbitRotation);
    const float orbitA = R * kOrbitA;
    const float orbitB = R * kOrbitB;

    auto* out = static_cast<uint32_t*>(bits);
    constexpr int kSamples = 3; // 3x3 supersampling
    constexpr float inv = 1.0f / static_cast<float>(kSamples * kSamples);

    for (int py = 0; py < size; ++py)
    {
        for (int px = 0; px < size; ++px)
        {
            Rgba acc{};
            for (int sy = 0; sy < kSamples; ++sy)
            {
                for (int sx = 0; sx < kSamples; ++sx)
                {
                    const float x = static_cast<float>(px) +
                                    (static_cast<float>(sx) + 0.5f) / kSamples - half;
                    const float y = static_cast<float>(py) +
                                    (static_cast<float>(sy) + 0.5f) / kSamples - half;

                    Rgba p{};

                    // Violet halo.
                    const float distance = std::sqrt(x * x + y * y);
                    const float halo = std::exp(-std::pow((distance - R) / (R * 0.45f), 2.0f));
                    over(p, 0.42f, 0.24f, 0.86f, halo * 0.30f);

                    // Ring, lit from the upper left.
                    const float ringCoverage = coverage(distance - R, R * kRingThickness * 0.5f, feather);
                    if (ringCoverage > 0.0f)
                    {
                        const float light = ringLight(std::atan2(y, x));
                        over(p,
                             0.53f + 0.36f * light,
                             0.33f + 0.45f * light,
                             0.96f + 0.04f * light,
                             ringCoverage);
                    }

                    // Orbit band.
                    const float qx = x * cosR - y * sinR;
                    const float qy = x * sinR + y * cosR;
                    const float f = std::sqrt((qx * qx) / (orbitA * orbitA) +
                                              (qy * qy) / (orbitB * orbitB));
                    if (f > 0.0001f)
                    {
                        const float gx = qx / (orbitA * orbitA * f);
                        const float gy = qy / (orbitB * orbitB * f);
                        const float grad = std::max(1e-5f, std::sqrt(gx * gx + gy * gy));
                        const float orbit = coverage((f - 1.0f) / grad, R * kOrbitStroke * 0.5f, feather);
                        over(p, 0.93f, 0.90f, 1.0f, orbit);
                    }

                    // Spark.
                    if (R > 5.0f && insidePolygon(spark, 8, x, y))
                        over(p, 1.0f, 1.0f, 1.0f, 1.0f);

                    acc.r += p.r; acc.g += p.g; acc.b += p.b; acc.a += p.a;
                }
            }

            // Premultiplied BGRA, matching the shell's AlphaBlend draw path.
            const auto ch = [](float v) {
                return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
            };
            out[static_cast<size_t>(py) * size + px] =
                (ch(acc.a * inv) << 24) | (ch(acc.r * inv) << 16) |
                (ch(acc.g * inv) << 8) | ch(acc.b * inv);
        }
    }

    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    HICON handle = CreateIconIndirect(&info);
    DeleteObject(color);
    if (mask) DeleteObject(mask);
    return handle;
}

} // namespace icon
} // namespace ui
} // namespace ua

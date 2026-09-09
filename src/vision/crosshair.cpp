#include "vision/crosshair.h"

#include <algorithm>
#include <cstring>

namespace ua
{
namespace
{

constexpr float kPi = 3.14159265f;

// Snap to half pixels so 1px/2px lines stay crisp instead of fuzzy.
float snapHalf(float v)
{
    return std::round(v * 2.0f) * 0.5f;
}

struct Arm
{
    float dx = 0, dy = 0; // unit direction
};

void rotatedArms(const Arm* base, int count, float degrees, Arm* out)
{
    const float rad = degrees * kPi / 180.0f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    for (int i = 0; i < count; ++i)
    {
        out[i].dx = base[i].dx * c - base[i].dy * s;
        out[i].dy = base[i].dx * s + base[i].dy * c;
    }
}

void pushArm(CrosshairGeometry& geo, float cx, float cy, const Arm& arm,
             float gap, float length, float width, uint32_t color, float opacity)
{
    if (length <= 0.0f || width <= 0.0f)
        return;
    XHLine line;
    line.x1 = snapHalf(cx + arm.dx * gap);
    line.y1 = snapHalf(cy + arm.dy * gap);
    line.x2 = snapHalf(cx + arm.dx * (gap + length));
    line.y2 = snapHalf(cy + arm.dy * (gap + length));
    line.width = width;
    line.color = color;
    line.opacity = opacity;
    geo.lines.push_back(line);
}

} // namespace

bool styleHasDot(int style)
{
    return style == static_cast<int>(CrosshairStyle::Dot) ||
           style == static_cast<int>(CrosshairStyle::CrossDot) ||
           style == static_cast<int>(CrosshairStyle::CircleDot);
}

void sanitizeCrosshair(CrosshairSettings& s)
{
    s.style = std::clamp(s.style, 0, static_cast<int>(CrosshairStyle::Tee));
    s.length = std::clamp(s.length, 1, 30);
    s.gap = std::clamp(s.gap, 0, 20);
    s.thickness = std::clamp(s.thickness, 1, 8);
    s.dotSize = std::clamp(s.dotSize, 1, 10);
    s.opacity = std::clamp(s.opacity, 0.1f, 1.0f);
    s.outlineThickness = std::clamp(s.outlineThickness, 1, 5);
    s.outlineOpacity = std::clamp(s.outlineOpacity, 0.1f, 1.0f);
    s.circleRadius = std::clamp(s.circleRadius, 2, 30);
    s.rotation = std::clamp(s.rotation, 0.0f, 45.0f);
    s.offsetX = std::clamp(s.offsetX, -100, 100);
    s.offsetY = std::clamp(s.offsetY, -100, 100);
    s.topLength = std::clamp(s.topLength, 1, 30);
    s.bottomLength = std::clamp(s.bottomLength, 1, 30);
    s.leftLength = std::clamp(s.leftLength, 1, 30);
    s.rightLength = std::clamp(s.rightLength, 1, 30);
}

CrosshairDraw buildCrosshair(const CrosshairSettings& s, float cx, float cy)
{
    CrosshairDraw draw;
    const CrosshairStyle style =
        static_cast<CrosshairStyle>(std::clamp(s.style, 0, static_cast<int>(CrosshairStyle::Tee)));
    const float thickness = std::max(0.5f, static_cast<float>(s.thickness));
    const float dotSize = std::max(0.5f, static_cast<float>(s.dotSize));
    const float outlineExtra = s.outline ? std::max(0.0f, static_cast<float>(s.outlineThickness)) : 0.0f;
    const uint32_t dotCol = s.separateDotColor ? s.dotColor : s.color;

    // Canonical arms pair a direction with its length BEFORE rotation, so
    // independent lengths stay attached to top/bottom/left/right.
    struct NamedArm
    {
        Arm dir;
        float len;
    };
    NamedArm named[4];
    int namedCount = 0;
    switch (style)
    {
        case CrosshairStyle::Cross:
        case CrosshairStyle::CrossDot:
            named[0] = { { 0, -1 }, static_cast<float>(s.independentArms ? s.topLength : s.length) };
            named[1] = { { 0, 1 }, static_cast<float>(s.independentArms ? s.bottomLength : s.length) };
            named[2] = { { -1, 0 }, static_cast<float>(s.independentArms ? s.leftLength : s.length) };
            named[3] = { { 1, 0 }, static_cast<float>(s.independentArms ? s.rightLength : s.length) };
            namedCount = 4;
            break;
        case CrosshairStyle::Tee:
            named[0] = { { -1, 0 }, static_cast<float>(s.independentArms ? s.leftLength : s.length) };
            named[1] = { { 1, 0 }, static_cast<float>(s.independentArms ? s.rightLength : s.length) };
            named[2] = { { 0, 1 }, static_cast<float>(s.independentArms ? s.bottomLength : s.length) };
            namedCount = 3;
            break;
        default:
            break;
    }

    if (namedCount > 0)
    {
        Arm base[4];
        for (int i = 0; i < namedCount; ++i)
            base[i] = named[i].dir;
        Arm rotated[4];
        rotatedArms(base, namedCount, s.rotation, rotated);
        for (int i = 0; i < namedCount; ++i)
        {
            pushArm(draw.main, cx, cy, rotated[i], static_cast<float>(s.gap), named[i].len,
                    thickness, s.color, s.opacity);
            if (s.outline && outlineExtra > 0.0f)
                pushArm(draw.outline, cx, cy, rotated[i], static_cast<float>(s.gap), named[i].len,
                        thickness + outlineExtra * 2.0f, s.outlineColor, s.outlineOpacity);
        }
    }

    if (style == CrosshairStyle::Circle || style == CrosshairStyle::CircleDot)
    {
        const float radius = std::max(1.0f, static_cast<float>(s.circleRadius));
        XHRing ring{ snapHalf(cx), snapHalf(cy), radius, thickness, s.color, s.opacity };
        draw.main.rings.push_back(ring);
        if (s.outline && outlineExtra > 0.0f)
        {
            XHRing oring{ snapHalf(cx), snapHalf(cy), radius,
                          thickness + outlineExtra * 2.0f, s.outlineColor, s.outlineOpacity };
            draw.outline.rings.push_back(oring);
        }
    }

    if (styleHasDot(static_cast<int>(style)) || s.centerDot)
    {
        XHDot dot{ snapHalf(cx), snapHalf(cy), dotSize, dotCol, s.opacity };
        draw.main.dots.push_back(dot);
        if (s.outline && outlineExtra > 0.0f)
        {
            XHDot odot{ snapHalf(cx), snapHalf(cy), dotSize + outlineExtra,
                        s.outlineColor, s.outlineOpacity };
            draw.outline.dots.push_back(odot);
        }
    }

    return draw;
}

CrosshairSettings defaultCrosshair()
{
    return CrosshairSettings{}; // struct defaults ARE the Default profile
}

bool crosshairLooksSame(const CrosshairSettings& a, const CrosshairSettings& b)
{
    return a.style == b.style && a.length == b.length && a.gap == b.gap &&
           a.thickness == b.thickness && a.centerDot == b.centerDot &&
           a.dotSize == b.dotSize && a.color == b.color && a.opacity == b.opacity &&
           a.outline == b.outline && a.outlineThickness == b.outlineThickness &&
           a.outlineColor == b.outlineColor && a.outlineOpacity == b.outlineOpacity &&
           a.circleRadius == b.circleRadius && a.rotation == b.rotation &&
           a.offsetX == b.offsetX && a.offsetY == b.offsetY &&
           a.independentArms == b.independentArms && a.topLength == b.topLength &&
           a.bottomLength == b.bottomLength && a.leftLength == b.leftLength &&
           a.rightLength == b.rightLength && a.separateDotColor == b.separateDotColor &&
           a.dotColor == b.dotColor;
}

} // namespace ua

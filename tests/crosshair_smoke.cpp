// Regression tests for the custom crosshair system: defaults, clamping,
// Default/equality, shared geometry invariants (arms, dot color), profile
// storage rules, and config round-trip.
#include "core/config.h"
#include "vision/crosshair.h"

#include <cmath>
#include <cstdio>

namespace
{

int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #cond); } \
} while (0)

bool approx(float a, float b, float eps = 0.6f)
{
    return std::abs(a - b) <= eps;
}

// Closest distance from the origin to any arm endpoint (gap check).
float minEndpointDist(const ua::CrosshairGeometry& geo)
{
    float best = 1e9f;
    for (const auto& l : geo.lines)
    {
        best = std::min(best, std::sqrt(l.x1 * l.x1 + l.y1 * l.y1));
        best = std::min(best, std::sqrt(l.x2 * l.x2 + l.y2 * l.y2));
    }
    return best;
}

} // namespace

int main()
{
    using namespace ua;

    // ---- defaults: OFF, clean FPS Cross look ----
    {
        CrosshairSettings s;
        CHECK(s.enabled == false);
        CHECK(s.style == static_cast<int>(CrosshairStyle::Cross));
        CHECK(s.length == 6 && s.gap == 3 && s.thickness == 2);
        CHECK(s.color == 0xFFFFFFFFu);
        CHECK(s.outline == true);
        CHECK(s.independentArms == false);
        CHECK(s.separateDotColor == false);
        CHECK(crosshairLooksSame(s, defaultCrosshair()));
    }

    // ---- sanitize clamps garbage ( incl. dropped XShape -> Tee ) ----
    {
        CrosshairSettings s;
        s.length = 999;
        s.gap = -5;
        s.thickness = 0;
        s.dotSize = 50;
        s.opacity = 5.0f;
        s.outlineThickness = -2;
        s.circleRadius = 1000;
        s.rotation = 720.0f;
        s.offsetX = 500;
        s.topLength = -3;
        s.style = 99;
        sanitizeCrosshair(s);
        CHECK(s.length == 30 && s.gap == 0 && s.thickness == 1);
        CHECK(s.dotSize == 10 && s.opacity == 1.0f);
        CHECK(s.outlineThickness == 1 && s.circleRadius == 30);
        CHECK(s.rotation == 45.0f && s.offsetX == 100);
        CHECK(s.topLength == 1);
        CHECK(s.style == static_cast<int>(CrosshairStyle::Tee));
    }

    // ---- cross geometry: 4 arms, gap respected, no center overdraw ----
    {
        CrosshairSettings s;
        s.length = 6;
        s.gap = 3;
        s.outline = false;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.main.lines.size() == 4);
        CHECK(d.main.rings.empty() && d.main.dots.empty());
        CHECK(approx(minEndpointDist(d.main), 3.0f));
        CHECK(d.outline.empty());
    }

    // ---- outline pass mirrors the main pass, expanded ----
    {
        CrosshairSettings s;
        s.outlineThickness = 1;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.outline.lines.size() == 4);
        CHECK(approx(d.outline.lines[0].width, d.main.lines[0].width + 2.0f));
    }

    // ---- independent arms: per-arm lengths land on the right arms ----
    {
        CrosshairSettings s;
        s.independentArms = true;
        s.topLength = 10;
        s.bottomLength = 4;
        s.leftLength = 6;
        s.rightLength = 6;
        s.gap = 2;
        s.outline = false;
        s.rotation = 0.0f;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.main.lines.size() == 4);
        float topEnd = 0, bottomEnd = 0;
        for (const auto& l : d.main.lines)
        {
            const float far = std::max(std::sqrt(l.x1 * l.x1 + l.y1 * l.y1),
                                       std::sqrt(l.x2 * l.x2 + l.y2 * l.y2));
            if (l.y2 < -1.0f || l.y1 < -1.0f)
                topEnd = std::max(topEnd, far); // upward arm
            if (l.y2 > 1.0f || l.y1 > 1.0f)
                bottomEnd = std::max(bottomEnd, far); // downward arm
        }
        CHECK(approx(topEnd, 12.0f));    // gap 2 + top 10
        CHECK(approx(bottomEnd, 6.0f));  // gap 2 + bottom 4
    }

    // ---- rotation 45 turns cross arms diagonal ----
    {
        CrosshairSettings s;
        s.rotation = 45.0f;
        s.outline = false;
        const CrosshairDraw d = buildCrosshair(s, 100.0f, 100.0f);
        bool diagonal = false;
        for (const auto& l : d.main.lines)
        {
            const float dx = std::abs(l.x2 - l.x1);
            const float dy = std::abs(l.y2 - l.y1);
            if (dx > 1.0f && dy > 1.0f && approx(dx, dy, 1.0f))
                diagonal = true;
        }
        CHECK(diagonal);
    }

    // ---- circle: centered ring, no arms; dot variant adds exactly one dot ----
    {
        CrosshairSettings s;
        s.style = static_cast<int>(CrosshairStyle::Circle);
        s.circleRadius = 8;
        s.outline = false;
        CrosshairDraw d = buildCrosshair(s, 50.0f, 60.0f);
        CHECK(d.main.lines.empty() && d.main.rings.size() == 1);
        CHECK(approx(d.main.rings[0].cx, 50.0f) && approx(d.main.rings[0].cy, 60.0f));
        CHECK(approx(d.main.rings[0].radius, 8.0f));
        CHECK(d.main.dots.empty());
        s.style = static_cast<int>(CrosshairStyle::CircleDot);
        d = buildCrosshair(s, 50.0f, 60.0f);
        CHECK(d.main.dots.size() == 1);
    }

    // ---- dot style: single dot, nothing else; no double dot with toggle ----
    {
        CrosshairSettings s;
        s.style = static_cast<int>(CrosshairStyle::Dot);
        s.centerDot = true;
        s.outline = false;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.main.dots.size() == 1);
        CHECK(d.main.lines.empty() && d.main.rings.empty());
    }

    // ---- separate dot color applies to the dot only ----
    {
        CrosshairSettings s;
        s.style = static_cast<int>(CrosshairStyle::CrossDot);
        s.separateDotColor = true;
        s.dotColor = 0xFF00FF00u;
        s.color = 0xFFFFFFFFu;
        s.outline = false;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.main.dots.size() == 1);
        CHECK(d.main.dots[0].color == 0xFF00FF00u);
        CHECK(d.main.lines[0].color == 0xFFFFFFFFu);
    }

    // ---- tee: exactly three arms, none pointing up ----
    {
        CrosshairSettings s;
        s.style = static_cast<int>(CrosshairStyle::Tee);
        s.outline = false;
        const CrosshairDraw d = buildCrosshair(s, 0.0f, 0.0f);
        CHECK(d.main.lines.size() == 3);
        for (const auto& l : d.main.lines)
            CHECK(l.y1 >= -0.6f); // no arm extends upward from center
    }

    // ---- offsets translate only (visual-only proof at math level) ----
    {
        CrosshairSettings s;
        s.outline = false;
        const CrosshairDraw a = buildCrosshair(s, 100.0f, 100.0f);
        s.offsetX = 10;
        s.offsetY = -7;
        const CrosshairDraw b = buildCrosshair(s, 110.0f, 93.0f);
        CHECK(a.main.lines.size() == b.main.lines.size());
        for (size_t i = 0; i < a.main.lines.size(); ++i)
        {
            CHECK(approx(a.main.lines[i].x1 + 10.0f, b.main.lines[i].x1));
            CHECK(approx(a.main.lines[i].y1 - 7.0f, b.main.lines[i].y1));
        }
    }

    // ---- config round-trip with profiles ----
    {
        Settings a;
        a.crosshair.enabled = true;
        a.crosshair.style = static_cast<int>(CrosshairStyle::CircleDot);
        a.crosshair.length = 9;
        a.crosshair.color = 0xFF00FF00u;
        a.crosshair.offsetX = -12;
        a.crosshair.independentArms = true;
        a.crosshair.topLength = 11;
        a.crosshairProfile = "Rifle";
        Settings::NamedCrosshair nc;
        nc.name = "Rifle";
        nc.settings = a.crosshair;
        a.crosshairCustom.push_back(nc);
        const nlohmann::json j = a.toJson();
        CHECK(j.contains("crosshair"));
        CHECK(j["crosshair"]["customProfiles"].size() == 1);
        Settings b;
        b.fromJson(j);
        CHECK(b.crosshair.enabled == true);
        CHECK(b.crosshairProfile == "Rifle");
        CHECK(b.crosshairCustom.size() == 1);
        CHECK(b.crosshairCustom[0].name == "Rifle");
        CHECK(b.crosshairCustom[0].settings.topLength == 11);
        CHECK(b.crosshair.length == 9);
        CHECK(b.crosshair.color == 0xFF00FF00u);
        CHECK(b.crosshair.offsetX == -12);
    }

    // ---- profile cap: load truncates beyond 5, save caps too ----
    {
        Settings a;
        for (int i = 0; i < 8; ++i)
        {
            Settings::NamedCrosshair nc;
            nc.name = "P" + std::to_string(i);
            a.crosshairCustom.push_back(nc);
        }
        const nlohmann::json j = a.toJson();
        CHECK(j["crosshair"]["customProfiles"].size() == 5);
        Settings b;
        b.fromJson(j);
        CHECK(b.crosshairCustom.size() == 5);
    }

    // ---- legacy + flat configs still load ----
    {
        Settings legacy;
        nlohmann::json old = nlohmann::json{ {"version", 9} };
        legacy.fromJson(old); // no "crosshair" section: must not crash
        CHECK(legacy.crosshair.enabled == false);
        CHECK(crosshairLooksSame(legacy.crosshair, defaultCrosshair()));

        // Previous flat iteration: whole object is the working set.
        nlohmann::json flat = nlohmann::json{
            {"version", 9},
            {"crosshair", {{"enabled", true}, {"length", 9}, {"style", 2}}},
        };
        Settings f;
        f.fromJson(flat);
        CHECK(f.crosshair.enabled == true);
        CHECK(f.crosshair.length == 9);
        CHECK(f.crosshairProfile == "Default");

        // Removed tick-crosshair migration.
        nlohmann::json tick = nlohmann::json{
            {"version", 9},
            {"visuals", {{"showCrosshair", true}, {"colorCrosshair", 4278255360u}}},
        };
        Settings t;
        t.fromJson(tick);
        CHECK(t.crosshair.enabled == true);
        CHECK(t.crosshair.color == 4278255360u);
    }

    if (failures == 0)
        std::printf("crosshair_smoke: all checks passed\n");
    else
        std::printf("crosshair_smoke: %d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}

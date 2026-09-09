// Regression tests for the enhanced low-FOV detection path.
// Fixed 300 context: A/B/C (context size), D (legacy OFF parity lives in
// aim_controller_smoke), E (lock eligibility), F/G (context visibility is
// render-only), H (settings persistence). Tracker behavior (temporal
// confirmation, truncation, association, hysteresis) is unchanged.
#include "aim/aim_controller.h"
#include "core/config.h"
#include "vision/low_fov.h"
#include "vision/overlay.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{

int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #cond); } \
} while (0)

class RecordingInput final : public ua::IInput
{
public:
    bool initialize() override { return true; }
    void moveRelative(int moveX, int moveY) override { dx = moveX; dy = moveY; }
    void clickLeft() override { ++clicks; }
    bool isReady() const override { return true; }
    int dx = 0;
    int dy = 0;
    int clicks = 0;
};

ua::Detection makeBox(float x, float y, float w, float h, float conf = 0.9f)
{
    ua::Detection d;
    d.x = x;
    d.y = y;
    d.width = w;
    d.height = h;
    d.confidence = conf;
    d.classId = 0;
    return d;
}

// Fixed 300 context, configurable lock -> center (150,150).
struct Rig
{
    RecordingInput input;
    ua::AimController controller;
    ua::Settings settings;

    explicit Rig(int lock = 120)
    {
        settings.trackingEnabled = true;
        settings.holdToActivate = false;
        settings.trackingSpeed = 100;
        settings.trackingDamp = 0;
        settings.smoothing = 0.0f;
        settings.deadzone = 0.5f;
        settings.confidenceThreshold = 10;
        settings.aimZone = 1; // chest, ratio 0.32
        settings.aimOffsetX = 0;
        settings.aimOffsetY = 0;
        settings.enhancedLowFov = true;
        settings.fovSize = lock;
        controller.setInput(&input);
        controller.updateSettings(settings);
    }

    int tick(const std::vector<ua::Detection>& dets)
    {
        input.dx = 0;
        input.dy = 0;
        return controller.tick(dets, 300, 300);
    }
};

// Box whose chest point lands exactly on (px, py): centerX=px, y=py-0.32*h.
ua::Detection boxAtPoint(float px, float py, float size = 100.0f, float conf = 0.9f)
{
    return makeBox(px - size * 0.5f, py - size * 0.32f, size, size, conf);
}

} // namespace

int main()
{
    using namespace ua::lowfov;

    // ---- A/B/C: fixed 300 context regardless of lock FOV ----
    CHECK(kEnhancedContextFov == 300);
    CHECK(contextSize(120, true) == 300);
    CHECK(contextSize(80, true) == 300);
    CHECK(contextSize(200, true) == 300);
    CHECK(contextSize(120, false) == 120); // OFF = lock FOV (legacy)
    CHECK(contextSize(80, false) == 80);

    // ---- truncation flags (pure) ----
    {
        ua::Detection edge = makeBox(0.0f, 50.0f, 40.0f, 40.0f);
        const unsigned flags = truncationFlags(edge, 300, 300, 4.0f);
        CHECK(isTruncated(flags));
        CHECK((flags & TruncLeft) != 0);
        ua::Detection middle = makeBox(130.0f, 130.0f, 40.0f, 40.0f);
        CHECK(!isTruncated(truncationFlags(middle, 300, 300, 4.0f)));
    }

    // ---- association (pure) ----
    {
        ua::Detection a = makeBox(130, 130, 40, 40);
        ua::Detection b = makeBox(134, 132, 40, 40); // slight move
        ua::Detection far = makeBox(10, 10, 40, 40); // far away
        Params p;
        CHECK(sameTrack(a, b, p));
        CHECK(!sameTrack(a, far, p));
    }

    // ---- point-in-lock (pure): 120 lock inside 300 context ----
    CHECK(pointInLockFov(150, 150, 120, 300, 300));   // center
    CHECK(!pointInLockFov(260, 255, 120, 300, 300));  // context corner, outside lock

    // ---- single-frame false positive never selects ----
    {
        Rig rig;
        std::vector<ua::Detection> one{ boxAtPoint(180, 150) };
        rig.tick(one);
        for (int i = 0; i < 3; ++i)
            rig.tick({});
        CHECK(rig.controller.currentTarget() == -1);
        CHECK(rig.input.dx == 0 && rig.input.dy == 0);
    }

    // ---- persistent target confirms fast and moves ----
    {
        Rig rig;
        std::vector<ua::Detection> dets{ boxAtPoint(180, 150) };
        int locked = -1;
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0);
        CHECK(rig.input.dx != 0); // 30px off-center must produce a move
    }

    // ---- E: inside 300 context but outside 120 lock is never selected ----
    {
        Rig rig;
        std::vector<ua::Detection> dets{ boxAtPoint(260, 255, 30.0f) };
        int locked = -1;
        for (int i = 0; i < 6; ++i)
            locked = rig.tick(dets);
        CHECK(locked == -1);
        CHECK(rig.input.dx == 0 && rig.input.dy == 0);
    }

    // ---- box extends past lock, point inside -> eligible ----
    {
        Rig rig;
        // Wide box centered on the crosshair: edges leave the 120 lock
        // circle while the chest point sits dead center.
        std::vector<ua::Detection> dets{ boxAtPoint(150, 150, 200.0f) };
        int locked = -1;
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0);
    }

    // ---- hysteresis keeps current target on marginal challenge ----
    {
        Rig rig;
        ua::Detection a = boxAtPoint(190, 150); // dist 40
        ua::Detection b = boxAtPoint(100, 150); // dist 50
        std::vector<ua::Detection> dets{ a, b };
        int locked = -1;
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0);
        // B creeps 5px closer (inside the 14px hysteresis margin).
        ua::Detection b2 = boxAtPoint(105, 150); // dist 45 vs A's 40
        std::vector<ua::Detection> dets2{ a, b2 };
        for (int i = 0; i < 3; ++i)
            locked = rig.tick(dets2);
        CHECK(locked == 0);
    }

    // ---- F/G: context visualization is render-only ----
    // Inference context never consults the visibility flag: it is 300
    // whenever enhanced is ON, independent of showContextWindowFov.
    CHECK(contextSize(120, true) == 300);
    CHECK(shouldDrawContext(true, false) == false);  // F: hidden, still 300
    CHECK(shouldDrawContext(true, true) == true);    // G: grey ring drawn
    CHECK(shouldDrawContext(false, true) == false);  // OFF: nothing drawn
    CHECK(shouldDrawContext(false, false) == false);

    // ---- H: settings round-trip (old aiContextScale simply ignored) ----
    {
        ua::Settings a;
        a.enhancedLowFov = true;
        a.showContextWindowFov = true;
        nlohmann::json j = a.toJson();
        CHECK(!j["detection"].contains("aiContextScale")); // never written back
        j["detection"]["aiContextScale"] = 2.5; // stale file from v1
        ua::Settings b;
        b.enhancedLowFov = false;
        b.showContextWindowFov = false;
        b.fromJson(j); // must not crash, must restore the real flags
        CHECK(b.enhancedLowFov == true);
        CHECK(b.showContextWindowFov == true);
    }

    // ---- overlay cache key tracks every visual input ----
    // Regression test for the stuck-circle bug: with a fixed 300 context the
    // capture size never moves, so the key MUST change on lock/visual edits
    // or the overlay keeps drawing stale geometry.
    {
        ua::Settings s;
        s.fovSize = 120;
        s.enhancedLowFov = true;
        s.showContextWindowFov = false;
        const uint64_t base = ua::overlayVisualKey(s, 300, 300);
        ua::Settings changed = s;
        changed.fovSize = 140;
        CHECK(ua::overlayVisualKey(changed, 300, 300) != base); // lock resize redraws
        changed = s;
        changed.showContextWindowFov = true;
        CHECK(ua::overlayVisualKey(changed, 300, 300) != base); // viz toggle redraws
        changed = s;
        changed.colorFovRing = 0xFFFF0000u;
        CHECK(ua::overlayVisualKey(changed, 300, 300) != base); // repaint redraws
        CHECK(ua::overlayVisualKey(s, 300, 300) == base);       // stable otherwise
        CHECK(ua::overlayVisualKey(s, 300, 300) == ua::overlayVisualKey(s, 300, 300));
    }

    // ---- eligibility follows live lock FOV with no reset ----
    {
        Rig rig; // lock 120 -> radius 60; point at dist 70 is outside
        std::vector<ua::Detection> dets{ boxAtPoint(220, 150) };
        int locked = -1;
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(locked == -1);
        // Grow the lock live on the SAME controller (tracks survive).
        rig.settings.fovSize = 160; // radius 80 > 70
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 3; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0); // same track, now eligible, no reset needed
        // And shrinking below it drops eligibility again, immediately.
        rig.settings.fovSize = 120;
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 2; ++i)
            locked = rig.tick(dets);
        CHECK(locked == -1);
    }

    // ---- acceptance: 100 -> 160 applies with NO toggle; toggle keeps 160 ----
    // Mirrors the manual regression test exactly: the lock must resize on the
    // FOV edit alone, and an Enhanced OFF/ON cycle must not jump or revert it.
    {
        Rig rig(100); // radius 50; point at dist 130 is outside
        CHECK(ua::lowfov::contextSize(100, true) == 300);
        std::vector<ua::Detection> dets{ boxAtPoint(280, 150) };
        int locked = -1;
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(locked == -1);
        // FOV edit only: no toggle, no reset, same controller/tracks.
        // Radius 80 still excludes the point at dist 130: honest negative.
        rig.settings.fovSize = 160;
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 3; ++i)
            locked = rig.tick(dets);
        CHECK(locked == -1); // still outside: 130 > 80, math is honest
        // Grow past the point: radius 140 > 130 -> eligible immediately.
        rig.settings.fovSize = 280;
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 3; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0);
        CHECK(ua::lowfov::contextSize(280, true) == 300); // context untouched
        // Toggle OFF: legacy path must use the CURRENT 280, not a stale 100.
        rig.settings.enhancedLowFov = false;
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 4; ++i)
            locked = rig.tick(dets);
        CHECK(rig.input.dx != 0 || rig.input.dy != 0); // legacy moves at 280
        // Toggle back ON: still 280, same point stays locked, no jump.
        rig.settings.enhancedLowFov = true;
        rig.controller.updateSettings(rig.settings);
        for (int i = 0; i < 3; ++i)
            locked = rig.tick(dets);
        CHECK(locked == 0);
    }

    // ---- adaptive context tiers: always bigger than the lock ----
    CHECK(ua::lowfov::contextSize(100, true) == 300);
    CHECK(ua::lowfov::contextSize(299, true) == 300);
    CHECK(ua::lowfov::contextSize(300, true) == 300);
    CHECK(ua::lowfov::contextSize(301, true) == 600);
    CHECK(ua::lowfov::contextSize(400, true) == 600);
    CHECK(ua::lowfov::contextSize(599, true) == 600);
    CHECK(ua::lowfov::contextSize(600, true) == 800);
    CHECK(ua::lowfov::contextSize(700, true) == 800);
    CHECK(ua::lowfov::contextSize(900, true) == 1100); // fallback guard
    for (int lock = 10; lock <= 1200; lock += 37)
        CHECK(ua::lowfov::contextSize(lock, true) >= lock); // never smaller
    CHECK(ua::lowfov::contextSize(400, false) == 400);     // OFF = lock

    if (failures == 0)
        std::printf("low_fov_smoke: all checks passed\n");
    else
        std::printf("low_fov_smoke: %d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}

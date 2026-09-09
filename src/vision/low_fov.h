#pragma once

#include "core/detection.h"

#include <algorithm>
#include <cmath>

namespace ua
{
namespace lowfov
{

// Tunables for the enhanced low-FOV path. Kept here (not in the normal UI)
// so the user-facing settings stay simple: two toggles.
struct Params
{
    int confirmHits = 2;          // detections needed inside confirmWindow
    int confirmWindow = 3;        // ...within this many recent frames
    int maxMissed = 2;            // coast this many empty frames before drop
    float assocIou = 0.30f;       // IoU needed to join an existing track
    float minStability = 0.20f;   // below this a confirmed track is dropped
    float hysteresisPx = 14.0f;   // current-target stickiness margin
    float largeAreaRatio = 0.50f; // above this a box counts as "very large"
    int strongConfirmHits = 3;    // required hits for truncated/very large boxes
};

// Adaptive AI context tiers (absolute FOV, never multipliers). The context
// must always fully contain the lock FOV, so it steps up as the user FOV
// grows past each tier.
constexpr int kContextSmall = 300;
constexpr int kContextMedium = 600;
constexpr int kContextLarge = 800;
constexpr int kContextFallbackPadding = 200;

// Fixed legacy alias kept for clarity at call sites that mean "base tier".
constexpr int kEnhancedContextFov = kContextSmall;

inline int enhancedContextFov(int lockFov)
{
    lockFov = std::max(1, lockFov);
    int context;
    if (lockFov <= kContextSmall)
        context = kContextSmall;
    else if (lockFov < kContextMedium)
        context = kContextMedium;
    else
        context = kContextLarge;
    // Hard invariant, including future sizes past the largest tier: the
    // context is never smaller than the lock (exact tier hits like 300->300
    // are the intended steady states; anything past its tier gets +200).
    if (lockFov > context)
        context = lockFov + kContextFallbackPadding;
    return context;
}

// Context (AI) region side for a given lock FOV.
// ON  -> adaptive tiered context, whatever the lock FOV is.
// OFF -> context equals the lock FOV (legacy behavior).
inline int contextSize(int lockFov, bool enabled)
{
    if (!enabled)
        return std::max(1, lockFov);
    return enhancedContextFov(lockFov);
}

// Render-only gate: the grey context ring is drawn only while enhanced
// detection runs AND the user left the visualization on. Inference never
// consults this.
inline bool shouldDrawContext(bool enhanced, bool showContextWindow)
{
    return enhanced && showContextWindow;
}

// Single diameter->radius conversion for every lock-FOV circle, so the
// overlay and the eligibility math can never disagree on the scale.
inline float radiusFor(int diameter)
{
    return std::max(1, diameter) * 0.5f;
}
// True when a target point (context-frame coords) lies inside the lock FOV:
// a circle of lockFov diameter centered in the contextW x contextH frame.
// The box itself may extend beyond the lock FOV; only the point matters.
inline bool pointInLockFov(float px, float py, int lockFov, int contextW, int contextH)
{
    const float cx = contextW * 0.5f;
    const float cy = contextH * 0.5f;
    const float radius = radiusFor(lockFov);
    const float dx = px - cx;
    const float dy = py - cy;
    return (dx * dx + dy * dy) <= radius * radius;
}

enum TruncSide : unsigned
{
    TruncNone = 0,
    TruncTop = 1u << 0,
    TruncBottom = 1u << 1,
    TruncLeft = 1u << 2,
    TruncRight = 1u << 3,
};

// Bitmask of context-crop edges the box touches (within margin px).
inline unsigned truncationFlags(const Detection& d, int contextW, int contextH, float margin)
{
    unsigned flags = TruncNone;
    if (d.y <= margin) flags |= TruncTop;
    if (d.x <= margin) flags |= TruncLeft;
    if (d.x + d.width >= contextW - margin) flags |= TruncRight;
    if (d.y + d.height >= contextH - margin) flags |= TruncBottom;
    return flags;
}

inline bool isTruncated(unsigned flags) { return flags != TruncNone; }

// Edge margin scales mildly with lock size so tiny FOVs stay sensitive
// without going noisy on large ones.
inline float edgeMargin(int lockFov)
{
    return std::clamp(lockFov * 0.04f, 2.0f, 8.0f);
}

inline float boxArea(const Detection& d)
{
    return std::max(0.0f, d.width) * std::max(0.0f, d.height);
}

inline float areaRatio(const Detection& d, int contextW, int contextH)
{
    const float ctx = static_cast<float>(std::max(1, contextW)) *
                      static_cast<float>(std::max(1, contextH));
    return boxArea(d) / ctx;
}

inline float boxIoU(const Detection& a, const Detection& b)
{
    const float x1 = std::max(a.x, b.x);
    const float y1 = std::max(a.y, b.y);
    const float x2 = std::min(a.x + a.width, b.x + b.width);
    const float y2 = std::min(a.y + a.height, b.y + b.height);
    const float inter = std::max(0.0f, x2 - x1) * std::max(0.0f, y2 - y1);
    if (inter <= 0.0f)
        return 0.0f;
    const float uni = boxArea(a) + boxArea(b) - inter;
    return uni > 0.0f ? inter / uni : 0.0f;
}

inline float centerDistance(const Detection& a, const Detection& b)
{
    const float dx = a.centerX() - b.centerX();
    const float dy = a.centerY() - b.centerY();
    return std::sqrt(dx * dx + dy * dy);
}

// Association gate: same class plus IoU hit or a size-relative distance hit.
inline bool sameTrack(const Detection& a, const Detection& b, const Params& p)
{
    if (a.classId != b.classId)
        return false;
    if (boxIoU(a, b) >= p.assocIou)
        return true;
    const float sizeRef = std::sqrt(std::max(boxArea(a), boxArea(b)));
    const float gate = std::max(14.0f, sizeRef * 0.5f);
    return centerDistance(a, b) <= gate;
}

} // namespace lowfov
} // namespace ua

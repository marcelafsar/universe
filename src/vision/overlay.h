#pragma once

#include "core/config.h"
#include "core/detection.h"
#include "core/frame.h"
#include "vision/crosshair.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ua
{

struct OverlayOptions
{
    bool showBoxes = true;
    bool showTracer = true;
    bool showFovRing = true;
    bool showHeadDot = true;
    float opacity = 0.85f;
    uint32_t boxColor = 0xFF77B1FF;        // arctic blue, ARGB
    uint32_t targetColor = 0xFFFF6F97;     // locked target
    uint32_t tracerColor = 0xFFFFFFFF;     // white
    uint32_t fovColor = 0xFFFFFFFF;        // FOV ring
    uint32_t headDotColor = 0xFFFF6F97;    // head marker dot
    uint32_t contextColor = 0xFF8A93A3;    // AI context boundary (enhanced path)
    uint32_t unconfirmedColor = 0xFF5A5A5A; // detections the tracker distrusts
    int lockFovPixels = 0;                 // >0: draw lock circle at this radius + context ring
    bool showContextRing = true;           // render-only: grey context boundary on/off
    bool showCustomCrosshair = false;      // custom crosshair (topmost)
    CrosshairSettings crosshair;           // its settings (visual-only)
    int fovPixels = 240;
    int targetIndex = -1;                  // index into detections of locked target
    float centerX = 0;                     // crosshair position in frame coords
    float centerY = 0;
    float aimHeightRatio = 0.32f;
    int aimOffsetX = 0;
    int aimOffsetY = 0;
};

// Change-detection key for the FOV overlay window. EVERYTHING the overlay
// draws from must be mixed in here: any visual setting missing from this key
// will look "stuck" until some unrelated change forces a redraw.
uint64_t overlayVisualKey(const Settings& settings, int captureW, int captureH);

// Draws boxes/tracer/FOV ring directly into a BGRA8 frame.
void drawOverlay(Frame& frame, const std::vector<Detection>& detections, const OverlayOptions& opts);

// Writes a PNG to disk (simple encoder, no external deps). Used for the
// "save debug capture" debug feature. Returns true on success.
bool saveFramePng(const Frame& frame, const std::string& path);

} // namespace ua

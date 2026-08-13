#pragma once

#include "core/frame.h"

#include <windows.h>

namespace ua
{

// A source of screen frames. Implementations:
//   DxgiCapture  - Desktop Duplication (works everywhere, ~1-3ms)
//   GameCapture  - OBS game-capture-style wrapper (uses DXGI under the hood;
//                  drop in your OBS hook header to replace the back end)
class ICaptureSource
{
public:
    virtual ~ICaptureSource() = default;

    // Initialize the back end. `targetWindow` may be null for desktop capture.
    virtual bool initialize(HWND targetWindow) = 0;

    // Capture one frame into `out`. Returns false if no new frame was
    // available or capture is not ready (caller should keep the old frame).
    virtual bool grab(Frame& out) = 0;

    // Changes the centered capture region without rebuilding the inference
    // engine. Called by the capture thread for live FOV slider updates.
    virtual bool resizeRegion(int width, int height) = 0;

    // True when the source is initialized and capturing.
    virtual bool isReady() const = 0;

    // Region size that grab() fills.
    virtual int width() const = 0;
    virtual int height() const = 0;
};

} // namespace ua

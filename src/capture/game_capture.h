#pragma once

#include "capture/icapture.h"

#include <windows.h>
#include <memory>
#include <string>

namespace ua
{

// OBS game-capture style wrapper.
//
// Matches the API of the OBS-hook based header you were testing:
//     GameCapture capture(1920, 1080, 500, 500, "");
//     Frame frame = capture.get_frame();
//
// The OBS graphics-hook header was not included in the reference folder, so
// this implementation uses the DXGI Desktop Duplication back end (sub-ms to
// a few ms per frame). To switch to the OBS hook once you have its signed
// DLL, replace the back end in game_capture.cpp with your hook reader while
// keeping the same get_frame() interface - nothing else in the project
// changes, because everything talks to ICaptureSource.
class GameCapture
{
public:
    GameCapture(int screenWidth, int screenHeight, int captureWidth, int captureHeight,
                const std::string& targetWindow);

    bool initialize();
    bool isReady() const;

    // Returns the latest frame. An empty frame means "no new data yet".
    Frame get_frame();
    bool resizeRegion(int width, int height);

    int width() const { return m_captureW; }
    int height() const { return m_captureH; }
    RECT region() const;

    // The underlying capture back end. The pipeline uses this directly for
    // zero-copy grabs.
    ICaptureSource& source() { return *m_source; }

    // Auto game detection: find the foreground game window to center the
    // capture region on its client area.
    HWND findGameWindow() const;

private:
    int m_screenW;
    int m_screenH;
    int m_captureW;
    int m_captureH;
    std::string m_targetWindow;

    std::unique_ptr<ICaptureSource> m_source;
};

} // namespace ua

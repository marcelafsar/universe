#pragma once

#include "vision/crosshair.h"

#include <string>
#include <cstdint>
#include <filesystem>
#include <vector>
#include <nlohmann/json.hpp>

namespace ua
{

// All user-adjustable settings. Persisted to config.json next to the exe.
struct Settings
{
    // ---- Capture ----
    enum class CaptureMethod
    {
        DxgiDesktopDuplication = 0,
        ObsGameCapture = 1,
    };

    std::string captureMethod = "dxgi";      // "dxgi" | "obs"
    int screenWidth = 1920;                  // target screen (desktop) size
    int screenHeight = 1080;
    int captureWidth = 320;                  // kept in sync with fovSize
    int captureHeight = 320;
    bool autoGameDetection = true;           // reserved for future window tracking
    int monitorIndex = 0;                    // which display the AI watches (0 = primary)
    std::string targetWindowClass = "";      // reserved
    bool dllHookingOptimizations = true;     // OBS hook / in-process capture opt-in

    // ---- Aim ----
    bool trackingEnabled = false;            // safe default: never move on launch
    bool holdToActivate = false;
    std::string holdKey = "shift";           // shift | ctrl | alt | middle | side4 | side5 | none
    int holdVirtualKey = 0x10;                // Win32 VK code; configurable from the UI
    int fovSize = 320;                       // square capture side in pixels
    int trackingSpeed = 100;                 // 1..300, wider high-speed response range
    int trackingDamp = 50;                   // 0..200 near-target braking range
    int confidenceThreshold = 55;            // 0..100 -> 0.55
    int aimPoint = 38;                       // resolved box-relative aim height, 0..100
    int aimZone = 1;                         // 0=head, 1=chest, 2=body
    int aimOffsetX = 0;                      // direct horizontal offset in capture pixels
    int aimOffsetY = 0;                      // direct vertical offset in capture pixels
    float smoothing = 0.35f;                   // 0..1 exponential smoothing of output
    float deadzone = 1.5f;                   // px, stop when this close to target
    float maxPixelsPerTick = 120.0f;         // hard safety ceiling after response scaling
    int mouseSensitivityPercent = 100;       // linear multiplier for final move
    std::string inputMethod = "interception"; // "pimouse" | "gamepad" | "interception" | "sendinput"
    std::string piHost = "";                 // "" = try LAN conventions (raspberrypi.local, ...)
    int piPort = 0;                          // 0 = default 7331
    float gamepadStickScale = 120.0f;        // aim px error at full stick deflection
    bool gamepadInvertY = true;              // screen Y grows down, stick Y grows up
    bool triggerEnabled = false;             // click only when a detection covers screen center
    int triggerDelayMs = 20;                 // center confirmation / repeat delay

    // ---- Enhanced low-FOV detection (optional) ----
    bool enhancedLowFov = true;              // master toggle: fixed 300 context + stability filtering
    bool showContextWindowFov = false;       // render-only: draw the grey 300 context ring
    bool debugDetectionLogging = false;      // verbose per-track log (dev only, not in UI)

    // ---- Visuals ----
    bool showScreenCapture = false;          // debug preview is opt-in
    bool showDebugOverlay = true;            // what the AI sees (boxes+keypoints)
    bool showTracerLines = true;             // crosshair -> target line
    bool showTargetBoxes = true;             // bounding boxes from the model
    bool showFovRing = true;
    float overlayOpacity = 0.85f;            // 0..1
    bool showHeadDot = true;
    bool streamProof = true;                 // exclude UI/overlays from screen capture
    int uiTheme = 0;                         // 0 arctic white, 1 void purple, 2 crimson, 3 abyss
    bool uiSounds = true;                    // hover tick + click blip on UI buttons
    // Overlay paint, ARGB (alpha stays opaque; opacity slider controls fade).
    uint32_t colorFovRing = 0xFFFFFFFF;      // FOV circle
    uint32_t colorBoxes = 0xFF77B1FF;        // non-locked target boxes
    uint32_t colorLockedBox = 0xFFFF6F97;    // locked target box
    uint32_t colorTracer = 0xFFFFFFFF;       // locked-target tracer line
    uint32_t colorHeadDot = 0xFFFF6F97;      // head marker dot
    uint32_t colorContextRing = 0xFF8A93A3;  // AI context boundary ring

    // ---- Custom crosshair (visual-only, never touches detection) ----
    CrosshairSettings crosshair;             // live working set (rendered)
    std::string crosshairProfile = "Default"; // selected profile snapshot
    struct NamedCrosshair
    {
        std::string name;
        CrosshairSettings settings;
    };
    std::vector<NamedCrosshair> crosshairCustom; // max 5, Default is built-in

    // ---- Performance ----
    bool vsync = false;
    bool maxFpsEnabled = false;
    int fpsCap = 1000;                       // capture/UI ceiling, 30..1000
    bool showLatency = true;
    bool fastPreprocess = true;              // nearest resize for maximum AI throughput

    // ---- Inference ----
    std::string backend = "onnx";            // "onnx" | "tensorrt"
    std::string modelPath = "reference-best.fp16.onnx"; // fastest DirectML path; FP32 fallback is automatic
    std::string enginePath = "best.engine";  // tensorrt serialized engine
    int inputWidth = 640;                    // model input size
    int inputHeight = 640;
    float iouThreshold = 0.45f;

    // ---- Serialization ----
    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);
    void load(const std::filesystem::path& path);
    void save(const std::filesystem::path& path) const;
};

} // namespace ua

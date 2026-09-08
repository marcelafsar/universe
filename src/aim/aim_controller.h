#pragma once

#include "core/detection.h"
#include "core/config.h"
#include "input/iinput.h"

#include <atomic>
#include <mutex>
#include <vector>

namespace ua
{

// Picks the best target within the FOV and converts it into smooth relative
// mouse moves via the input back end.
//
// Behavior:
//   - Targets closer to the crosshair win (FOV is a circle, not a square).
//   - "Tracking speed" scales how far we move per tick toward the target.
//   - "Tracking damp" reduces the move as we approach the target (kills
//     overshoot) and also damps if we recently overshot (sign flip).
//   - "Smoothing" is an exponential moving average on the output delta.
class AimController
{
public:
    AimController() = default;

    void setInput(IInput* input) { m_input = input; }
    void updateSettings(const Settings& settings);
    void reset();

    // Runs one aim tick against the latest detections (capture-frame coords).
    // Returns the index of the locked target in `detections`, or -1.
    int tick(const std::vector<Detection>& detections, int captureW, int captureH);

    // Index of the current locked target (from the last tick).
    int currentTarget() const { return m_lockedIndex.load(); }
    bool activationActive() const;

    float lastDeltaX() const { return m_lastDx; }
    float lastDeltaY() const { return m_lastDy; }

    // Crosshair position within the capture frame (center by default).
    float crosshairX(int captureW) const { return captureW * 0.5f; }
    float crosshairY(int captureH) const { return captureH * 0.5f; }

private:
    struct LiveSettings
    {
        bool trackingEnabled = false;
        bool holdToActivate = false;
        int holdVirtualKey = 0;
        int trackingSpeed = 100;
        int trackingDamp = 50;
        int aimZone = 1;
        int aimOffsetX = 0;
        int aimOffsetY = 0;
        float smoothing = 0.35f;
        float deadzone = 1.5f;
        float maxPixelsPerTick = 120.0f;
        int mouseSensitivityPercent = 100;
        int confidenceThreshold = 55;
    };

    LiveSettings liveSettings() const;
    bool holdKeyActive(const LiveSettings& settings) const;

    mutable std::mutex m_settingsMutex;
    LiveSettings m_settings;
    std::atomic<bool> m_hasSettings{ false };
    IInput* m_input = nullptr;

    std::atomic<int> m_lockedIndex{ -1 };
    int m_lockedSlot = -1; // last tick's target slot; survives detector misses
    float m_smoothDx = 0.0f;
    float m_smoothDy = 0.0f;
    float m_filteredAimX = 0.0f;
    float m_filteredAimY = 0.0f;
    float m_fractionalX = 0.0f;
    float m_fractionalY = 0.0f;
    float m_lastDx = 0.0f;
    float m_lastDy = 0.0f;
    float m_lockX = 0.0f;
    float m_lockY = 0.0f;
    bool m_hasLock = false;
    bool m_filterInitialized = false;
    int m_confirmFrames = 0;
    int m_missedFrames = 0;
};

} // namespace ua

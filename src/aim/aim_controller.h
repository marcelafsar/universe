#pragma once

#include "core/detection.h"
#include "core/config.h"
#include "input/iinput.h"
#include "vision/low_fov.h"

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

    // Enhanced-path snapshot for the pipeline/UI (call right after tick,
    // same thread): per-detection confirmed flags aligned with the input,
    // plus track counts for the debug readout.
    struct TrackSummary
    {
        int tracks = 0;
        int confirmed = 0;
        int lockedTrackId = -1;
    };
    std::vector<char> lastConfirmed() const { return m_lastConfirmed; }
    TrackSummary trackSummary() const { return m_summary; }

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
        bool enhancedLowFov = false;
        int lockFov = 320;
        bool debugLogging = false;
    };

    LiveSettings liveSettings() const;
    bool holdKeyActive(const LiveSettings& settings) const;
    // Tells the input back end to neutralize (matters for velocity-style
    // back ends like the gamepad stick; mouse back ends ignore (0,0)).
    void recenterStick()
    {
        if (m_input)
            m_input->moveRelative(0, 0);
    }
    int tickLegacy(const std::vector<Detection>& detections, int captureW, int captureH,
                   const LiveSettings& settings, float cx, float cy, float contextFov,
                   float confThreshold);
    int tickEnhanced(const std::vector<Detection>& detections, int captureW, int captureH,
                     const LiveSettings& settings, float cx, float cy, int lockFov,
                     float confThreshold);
    void emitMove(float targetX, float targetY, float cx, float cy, float refFov,
                  const LiveSettings& settings);
    void resetTracks();

    struct Track
    {
        int id = -1;
        Detection box;
        float tx = 0.0f, ty = 0.0f; // target point (context-frame coords)
        float conf = 0.0f;
        float avgConf = 0.0f;
        int firstFrame = 0;
        int lastFrame = 0;
        int totalHits = 0;
        int recent = 0;             // 3-bit sliding match window
        int missed = 0;
        float stability = 0.0f;
        unsigned trunc = lowfov::TruncNone;
        float area = 0.0f;
    };
    static int recentHits(int recent)
    {
        return (recent & 1) + ((recent >> 1) & 1) + ((recent >> 2) & 1);
    }
    static bool trackConfirmed(const Track& t, const lowfov::Params& p)
    {
        const bool hard = lowfov::isTruncated(t.trunc) || t.area > p.largeAreaRatio;
        const int need = hard ? p.strongConfirmHits : p.confirmHits;
        return recentHits(t.recent) >= need;
    }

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
    // Enhanced-path state (inference thread only, via tick).
    std::vector<Track> m_tracks;
    int m_nextTrackId = 1;
    int m_frame = 0;
    int m_currentTrackId = -1;
    int m_prevMoveSlot = -1;
    std::vector<char> m_lastConfirmed;
    TrackSummary m_summary;
    lowfov::Params m_enhancedParams;
};

} // namespace ua

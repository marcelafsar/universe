#pragma once

#include "core/config.h"
#include "core/detection.h"
#include "core/frame.h"
#include "capture/game_capture.h"
#include "inference/iengine.h"
#include "input/iinput.h"
#include "aim/aim_controller.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ua
{

// Wires everything together with three roles:
//   capture thread  - grabs frames into `latestFrame`
//   inference thread- preprocesses, runs the model, postprocesses into
//                     `latestDetections`, then feeds the aim controller
//   UI thread       - reads latestFrame + latestDetections for rendering
//
// The capture and inference threads are decoupled with a "latest wins"
// handoff (no queue backpressure; the inference thread always works on the
// newest frame).
class VisionPipeline
{
public:
    VisionPipeline() = default;
    ~VisionPipeline();

    // Starts threads. Returns false if core components failed to init.
    bool start();

    void stop();

    // --- thread-safe state for the UI thread ---
    bool latestFrame(Frame& out) const;
    bool latestDetections(std::vector<Detection>& out, uint64_t& seq) const;
    int lockedTarget() const { return m_aim.currentTarget(); }

    // Latest detection sequence number.
    uint64_t detectionSequence() const;
    uint64_t frameSequence() const;

    // --- settings (set by UI before start / live) ---
    void setSettings(const Settings* settings)
    {
        m_settings = settings;
        if (settings) syncLiveSettings(*settings);
    }
    void syncLiveSettings(const Settings& settings);
    void setInput(IInput* input) { m_input = input; m_aim.setInput(input); }
    void requestCaptureSize(int side) { m_requestedCaptureSize.store(side); }

    // Access to the aim controller (for overlay target index).
    AimController& aim() { return m_aim; }

    bool running() const { return m_running.load(); }
    bool captureReady() const { return m_capture && m_capture->isReady(); }
    bool engineReady() const { return m_engine && m_engine->isLoaded(); }
    std::string engineName() const { return m_engine ? m_engine->name() : "offline"; }
    int detectionCount() const { return m_detectionCount.load(); }
    // Enhanced low-FOV state for the UI/debug overlay.
    int lockFovPx() const { return m_lastLockFov.load(); }
    int contextPx() const { return m_lastContext.load(); }
    bool enhancedActive() const { return m_enhanced.load(); }
    int trackCount() const { return m_trackCount.load(); }
    int confirmedTrackCount() const { return m_confirmedCount.load(); }
    RECT captureRegion() const
    {
        return RECT{ m_regionLeft.load(), m_regionTop.load(),
                     m_regionRight.load(), m_regionBottom.load() };
    }

    // Per-stage timing (ms, latest values, for the GUI latency readout).
    double captureMs() const { return m_captureMs.load(); }
    double preprocessMs() const { return m_preprocessMs.load(); }
    double inferMs() const { return m_inferMs.load(); }
    double postprocessMs() const { return m_postprocessMs.load(); }
    double captureFps() const { return m_captureFps.load(); }
    double inferenceFps() const { return m_inferenceFps.load(); }
    double processingCapacityFps() const
    {
        const double totalMs = m_preprocessMs.load() + m_inferMs.load() + m_postprocessMs.load();
        return totalMs > 0.0 ? 1000.0 / totalMs : 0.0;
    }

private:
    void captureLoop();
    void inferenceLoop();
    void processTrigger(const std::vector<Detection>& detections, int frameWidth, int frameHeight);

    const Settings* m_settings = nullptr;
    IInput* m_input = nullptr;
    std::unique_ptr<GameCapture> m_capture;
    std::unique_ptr<IInferenceEngine> m_engine;
    AimController m_aim;

    std::atomic<bool> m_running{ false };
    std::atomic<int> m_requestedCaptureSize{ 0 };
    std::atomic<bool> m_frameLimitEnabled{ false };
    std::atomic<int> m_frameLimitFps{ 1000 };
    std::atomic<bool> m_fastPreprocess{ true };
    std::atomic<int> m_confidenceThreshold{ 55 };
    std::atomic<bool> m_triggerEnabled{ false };
    std::atomic<int> m_triggerDelayMs{ 20 };
    // Enhanced low-FOV detection (master toggle + lock size).
    std::atomic<bool> m_enhanced{ true };
    std::atomic<int> m_lockFov{ 320 };
    std::atomic<int> m_lastLockFov{ 0 };
    std::atomic<int> m_lastContext{ 0 };
    std::atomic<int> m_trackCount{ 0 };
    std::atomic<int> m_confirmedCount{ 0 };
    ULONGLONG m_triggerCandidateSince = 0;
    ULONGLONG m_lastTriggerShot = 0;
    std::thread m_captureThread;
    std::thread m_inferenceThread;

    // Latest frame handoff.
    mutable std::mutex m_frameMutex;
    Frame m_latestFrame;
    std::condition_variable m_frameCv;

    // Latest detections handoff.
    mutable std::mutex m_detMutex;
    std::vector<Detection> m_latestDetections;
    uint64_t m_detSequence = 0;

    // Timing.
    std::atomic<double> m_captureMs{ 0.0 };
    std::atomic<double> m_preprocessMs{ 0.0 };
    std::atomic<double> m_inferMs{ 0.0 };
    std::atomic<double> m_postprocessMs{ 0.0 };
    std::atomic<double> m_captureFps{ 0.0 };
    std::atomic<double> m_inferenceFps{ 0.0 };
    std::atomic<int> m_detectionCount{ 0 };
    std::atomic<LONG> m_regionLeft{ 0 };
    std::atomic<LONG> m_regionTop{ 0 };
    std::atomic<LONG> m_regionRight{ 0 };
    std::atomic<LONG> m_regionBottom{ 0 };
};

} // namespace ua

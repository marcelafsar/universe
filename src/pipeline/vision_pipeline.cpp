#include "pipeline/vision_pipeline.h"

#include "capture/capture_factory.h"
#include "core/logger.h"
#include "core/timer.h"
#include "inference/engine_factory.h"
#include "input/input_factory.h"
#include "vision/postprocess.h"
#include "vision/preprocess.h"
#include "vision/low_fov.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>

namespace ua
{

VisionPipeline::~VisionPipeline()
{
    stop();
}

void VisionPipeline::syncLiveSettings(const Settings& settings)
{
    m_frameLimitEnabled.store(settings.maxFpsEnabled, std::memory_order_relaxed);
    m_frameLimitFps.store(std::clamp(settings.fpsCap, 30, 1000), std::memory_order_relaxed);
    m_fastPreprocess.store(settings.fastPreprocess, std::memory_order_relaxed);
    m_confidenceThreshold.store(std::clamp(settings.confidenceThreshold, 10, 99),
                                std::memory_order_relaxed);
    m_triggerEnabled.store(settings.triggerEnabled, std::memory_order_relaxed);
    m_triggerDelayMs.store(std::clamp(settings.triggerDelayMs, 0, 250),
                           std::memory_order_relaxed);
    m_enhanced.store(settings.enhancedLowFov, std::memory_order_relaxed);
    m_lockFov.store(std::clamp(settings.fovSize, 10, 600), std::memory_order_relaxed);
    m_aim.updateSettings(settings);
}

bool VisionPipeline::start()
{
    if (m_running.load())
        return true;
    if (!m_settings)
    {
        Logger::error("Pipeline start() called without settings");
        return false;
    }

    m_capture = createCapture(*m_settings);
    if (!m_capture)
        return false;

    m_engine = createEngine(*m_settings);
    if (!m_engine)
        return false;

    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_latestFrame = Frame{};
    }
    {
        std::lock_guard<std::mutex> lock(m_detMutex);
        m_latestDetections.clear();
        m_detSequence = 0;
    }
    m_aim.reset();
    m_detectionCount.store(0);
    m_trackCount.store(0);
    m_confirmedCount.store(0);
    m_triggerCandidateSince = 0;
    m_lastTriggerShot = 0;
    m_captureFps.store(0.0);
    m_inferenceFps.store(0.0);
    m_requestedCaptureSize.store(std::clamp(m_settings->fovSize, 10, 600));

    m_running.store(true);
    m_captureThread = std::thread(&VisionPipeline::captureLoop, this);
    m_inferenceThread = std::thread(&VisionPipeline::inferenceLoop, this);
    Logger::info("Vision pipeline started");
    return true;
}

void VisionPipeline::stop()
{
    if (!m_running.exchange(false))
        return;
    m_frameCv.notify_all();
    if (m_captureThread.joinable())
        m_captureThread.join();
    if (m_inferenceThread.joinable())
        m_inferenceThread.join();
    Logger::info("Vision pipeline stopped");
}

void VisionPipeline::captureLoop()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    // Retry init a few times (capture can fail while a game is starting).
    for (int attempt = 0; attempt < 5 && m_running.load(); ++attempt)
    {
        if (m_capture->initialize())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    if (m_capture->isReady())
    {
        const RECT region = m_capture->region();
        m_regionLeft.store(region.left);
        m_regionTop.store(region.top);
        m_regionRight.store(region.right);
        m_regionBottom.store(region.bottom);
    }

    Timer timer;
    Frame local;
    uint64_t capturedSequence = 0;
    auto fpsWindowStart = std::chrono::steady_clock::now();
    int fpsFrames = 0;

    while (m_running.load())
    {
        if (!m_capture->isReady())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        // Lock FOV stays user-sized; the capture is a fixed 300 context only
        // when the enhanced path is on. ONE crop, ONE inference — never two.
        const int lockSize = std::clamp(m_requestedCaptureSize.load(), 10, 600);
        const int contextSize = lowfov::contextSize(lockSize, m_enhanced.load(std::memory_order_relaxed));
        m_lastLockFov.store(lockSize);
        m_lastContext.store(contextSize);
        if (contextSize != m_capture->source().width() ||
            contextSize != m_capture->source().height())
        {
            if (m_capture->resizeRegion(contextSize, contextSize))
            {
                const RECT region = m_capture->region();
                m_regionLeft.store(region.left);
                m_regionTop.store(region.top);
                m_regionRight.store(region.right);
                m_regionBottom.store(region.bottom);
            }
        }

        timer.start();
        if (m_capture->source().grab(local) && !local.empty())
        {
            m_captureMs.store(timer.mark());
            local.sequence = ++capturedSequence;

            {
                std::lock_guard<std::mutex> lock(m_frameMutex);
                // Recycle the previous shared frame's allocation into the
                // capture buffer instead of allocating a new BGRA buffer.
                std::swap(m_latestFrame, local);
            }
            m_frameCv.notify_all();
            ++fpsFrames;
        }

        const auto fpsNow = std::chrono::steady_clock::now();
        const double fpsElapsed = std::chrono::duration<double>(fpsNow - fpsWindowStart).count();
        if (fpsElapsed >= 0.5)
        {
            m_captureFps.store(fpsFrames / fpsElapsed);
            fpsFrames = 0;
            fpsWindowStart = fpsNow;
        }

        // FPS cap for the capture loop.
        if (m_frameLimitEnabled.load(std::memory_order_relaxed))
        {
            const double frameTimeMs = 1000.0 /
                std::max(1, m_frameLimitFps.load(std::memory_order_relaxed));
            const double elapsed = timer.peek();
            if (elapsed < frameTimeMs)
            {
                std::this_thread::sleep_for(std::chrono::microseconds(
                    static_cast<long long>((frameTimeMs - elapsed) * 1000.0)));
            }
        }
        else
        {
            std::this_thread::yield();
        }
    }
}

void VisionPipeline::inferenceLoop()
{
    // Input-to-inference latency matters more than background UI work. Highest
    // stays below TIME_CRITICAL, so desktop/audio threads are not starved.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    Timer timer;
    Frame frame;
    TensorBuffer tensor;
    std::vector<float> rawOutput;
    uint64_t lastProcessedSequence = 0;
    auto fpsWindowStart = std::chrono::steady_clock::now();
    auto perfLogStart = fpsWindowStart;
    int fpsFrames = 0;

    while (m_running.load())
    {
        // Wait for a genuinely new frame. Previously the same frame was
        // inferred in a tight loop, producing many mouse moves for a single
        // desktop update and causing large, seemingly random jumps.
        {
            std::unique_lock<std::mutex> lock(m_frameMutex);
            m_frameCv.wait_for(lock, std::chrono::milliseconds(50), [&] {
                return !m_running.load() ||
                       (!m_latestFrame.empty() && m_latestFrame.sequence != lastProcessedSequence);
            });
            if (!m_running.load())
                break;
            if (m_latestFrame.empty() || m_latestFrame.sequence == lastProcessedSequence)
                continue;
            frame = m_latestFrame;
            lastProcessedSequence = frame.sequence;
        }

        // Preprocess.
        timer.start();
        preprocessFrame(frame, m_engine->inputWidth(), m_engine->inputHeight(), tensor,
                        m_fastPreprocess.load(std::memory_order_relaxed));
        m_preprocessMs.store(timer.mark());

        // Infer.
        timer.start();
        if (!m_engine->infer(tensor, rawOutput))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        m_inferMs.store(timer.mark());

        // Postprocess + aim.
        timer.start();
        const float confThreshold =
            static_cast<float>(m_confidenceThreshold.load(std::memory_order_relaxed)) / 100.0f;
        std::vector<Detection> detections = postprocess(
            rawOutput.data(), rawOutput.size(), tensor, confThreshold, m_settings->iouThreshold);
        m_detectionCount.store(static_cast<int>(detections.size()));
        m_postprocessMs.store(timer.mark());

        // Aim first: the enhanced tracker marks which detections it trusts.
        const bool enhanced = m_enhanced.load(std::memory_order_relaxed);
        m_aim.tick(detections, frame.width, frame.height);
        if (enhanced)
        {
            const std::vector<char> flags = m_aim.lastConfirmed();
            for (size_t i = 0; i < detections.size(); ++i)
                detections[i].confirmed = i < flags.size() && flags[i] != 0;
        }
        const AimController::TrackSummary summary = m_aim.trackSummary();
        m_trackCount.store(summary.tracks);
        m_confirmedCount.store(summary.confirmed);

        {
            std::lock_guard<std::mutex> lock(m_detMutex);
            m_latestDetections = detections;
            m_detSequence++;
        }

        if (enhanced)
        {
            // The trigger only fires on tracker-confirmed detections.
            std::vector<Detection> trusted;
            trusted.reserve(detections.size());
            for (const Detection& d : detections)
                if (d.confirmed)
                    trusted.push_back(d);
            processTrigger(trusted, frame.width, frame.height);
        }
        else
        {
            processTrigger(detections, frame.width, frame.height);
        }
        ++fpsFrames;
        const auto fpsNow = std::chrono::steady_clock::now();
        const double fpsElapsed = std::chrono::duration<double>(fpsNow - fpsWindowStart).count();
        if (fpsElapsed >= 0.5)
        {
            m_inferenceFps.store(fpsFrames / fpsElapsed);
            fpsFrames = 0;
            fpsWindowStart = fpsNow;
        }
        if (std::chrono::duration<double>(fpsNow - perfLogStart).count() >= 5.0)
        {
            Logger::info("Performance: CAP=" + std::to_string(static_cast<int>(m_captureFps.load())) +
                         " FPS AI=" + std::to_string(static_cast<int>(m_inferenceFps.load())) +
                         " FPS PRE=" + std::to_string(m_preprocessMs.load()) +
                         "ms INFER=" + std::to_string(m_inferMs.load()) + "ms");
            perfLogStart = fpsNow;
        }
    }
}

void VisionPipeline::processTrigger(const std::vector<Detection>& detections,
                                    int frameWidth, int frameHeight)
{
    if (!m_triggerEnabled.load(std::memory_order_relaxed) ||
        !m_input || !m_input->isReady())
    {
        m_triggerCandidateSince = 0;
        return;
    }

    // Never synthesize a click into the control panel itself.
    wchar_t foregroundClass[64]{};
    const HWND foreground = GetForegroundWindow();
    const HWND rootOwner = foreground ? GetAncestor(foreground, GA_ROOTOWNER) : nullptr;
    const HWND classWindow = rootOwner ? rootOwner : foreground;
    if (classWindow && GetClassNameW(classWindow, foregroundClass,
                                    static_cast<int>(std::size(foregroundClass))) > 0 &&
        std::wstring_view(foregroundClass) == L"UniverseAiWindow")
    {
        m_triggerCandidateSince = 0;
        return;
    }

    const float cx = frameWidth * 0.5f;
    const float cy = frameHeight * 0.5f;
    bool centerCovered = false;
    for (const Detection& detection : detections)
    {
        if (cx >= detection.x && cx <= detection.x + detection.width &&
            cy >= detection.y && cy <= detection.y + detection.height)
        {
            centerCovered = true;
            break;
        }
    }

    if (!centerCovered)
    {
        m_triggerCandidateSince = 0;
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (m_triggerCandidateSince == 0)
    {
        m_triggerCandidateSince = now;
        return;
    }

    const ULONGLONG delay = static_cast<ULONGLONG>(
        m_triggerDelayMs.load(std::memory_order_relaxed));
    const ULONGLONG cooldown = std::max<ULONGLONG>(16, delay);
    if (now - m_triggerCandidateSince >= delay && now - m_lastTriggerShot >= cooldown)
    {
        m_input->clickLeft();
        m_lastTriggerShot = now;
        m_triggerCandidateSince = now;
    }
}

bool VisionPipeline::latestFrame(Frame& out) const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    if (m_latestFrame.empty())
        return false;
    out = m_latestFrame;
    return true;
}

bool VisionPipeline::latestDetections(std::vector<Detection>& out, uint64_t& seq) const
{
    std::lock_guard<std::mutex> lock(m_detMutex);
    if (m_latestDetections.empty())
        return false;
    out = m_latestDetections;
    seq = m_detSequence;
    return true;
}

uint64_t VisionPipeline::detectionSequence() const
{
    std::lock_guard<std::mutex> lock(m_detMutex);
    return m_detSequence;
}

uint64_t VisionPipeline::frameSequence() const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    return m_latestFrame.sequence;
}

} // namespace ua

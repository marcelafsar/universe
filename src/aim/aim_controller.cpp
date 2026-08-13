#include "aim/aim_controller.h"
#include "aim/aim_point.h"

#include "core/logger.h"

#include <algorithm>
#include <cmath>
#include <windows.h>

namespace ua
{

namespace
{

// The extended 1..300 range reaches the full remaining distance at the top
// end. A value around 90 is deliberately much quicker than the old 0..100 map.
float speedGain(int speed)
{
    const float t = std::clamp(speed, 1, 300) / 100.0f;
    return std::min(1.0f, 0.035f + t * 0.48f);
}

// Damp factor: 1.0 far from center, shrinking toward 0 near the target.
// `damp` 0..200 controls how aggressive the slowdown is.
float dampFactor(float distance, float damp, float fovRadius)
{
    if (distance <= 0.0f)
        return 0.0f;
    const float t = std::clamp(damp, 0.0f, 200.0f) / 200.0f;
    const float zone = std::max(1.0f, fovRadius * 0.6f);
    const float ratio = distance / zone;
    if (ratio >= 1.0f)
        return 1.0f;
    const float eased = ratio * ratio * (3.0f - 2.0f * ratio);
    return (1.0f - t) + t * eased;
}

} // namespace

void AimController::updateSettings(const Settings& settings)
{
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    m_settings.trackingEnabled = settings.trackingEnabled;
    m_settings.holdToActivate = settings.holdToActivate;
    m_settings.holdVirtualKey = settings.holdVirtualKey;
    m_settings.trackingSpeed = settings.trackingSpeed;
    m_settings.trackingDamp = settings.trackingDamp;
    m_settings.aimZone = settings.aimZone;
    m_settings.aimOffsetX = settings.aimOffsetX;
    m_settings.aimOffsetY = settings.aimOffsetY;
    m_settings.smoothing = settings.smoothing;
    m_settings.deadzone = settings.deadzone;
    m_settings.maxPixelsPerTick = settings.maxPixelsPerTick;
    m_settings.mouseSensitivityPercent = settings.mouseSensitivityPercent;
    m_settings.confidenceThreshold = settings.confidenceThreshold;
    m_hasSettings = true;
}

AimController::LiveSettings AimController::liveSettings() const
{
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    return m_settings;
}

bool AimController::holdKeyActive(const LiveSettings& settings) const
{
    if (!settings.holdToActivate)
        return true;
    return settings.holdVirtualKey > 0 &&
           (GetAsyncKeyState(settings.holdVirtualKey) & 0x8000) != 0;
}

bool AimController::activationActive() const
{
    const LiveSettings settings = liveSettings();
    return m_hasSettings && settings.trackingEnabled &&
           m_input && m_input->isReady() && holdKeyActive(settings);
}

void AimController::reset()
{
    m_lockedIndex.store(-1);
    m_smoothDx = 0.0f;
    m_smoothDy = 0.0f;
    m_filteredAimX = 0.0f;
    m_filteredAimY = 0.0f;
    m_fractionalX = 0.0f;
    m_fractionalY = 0.0f;
    m_lastDx = 0.0f;
    m_lastDy = 0.0f;
    m_lockX = 0.0f;
    m_lockY = 0.0f;
    m_hasLock = false;
    m_filterInitialized = false;
    m_confirmFrames = 0;
    m_missedFrames = 0;
}

int AimController::tick(const std::vector<Detection>& detections, int captureW, int captureH)
{
    const LiveSettings settings = liveSettings();
    m_lockedIndex = -1;
    m_lastDx = 0.0f;
    m_lastDy = 0.0f;

    if (!m_hasSettings || !settings.trackingEnabled)
    {
        m_hasLock = false;
        m_confirmFrames = 0;
        m_missedFrames = 0;
        m_smoothDx = m_smoothDy = 0.0f;
        m_fractionalX = m_fractionalY = 0.0f;
        m_filterInitialized = false;
        return -1;
    }
    if (!m_input || !m_input->isReady())
    {
        m_hasLock = false;
        m_confirmFrames = 0;
        m_missedFrames = 0;
        m_fractionalX = m_fractionalY = 0.0f;
        m_filterInitialized = false;
        return -1;
    }
    if (!holdKeyActive(settings))
    {
        m_hasLock = false;
        m_confirmFrames = 0;
        m_missedFrames = 0;
        m_smoothDx = m_smoothDy = 0.0f;
        m_fractionalX = m_fractionalY = 0.0f;
        m_filterInitialized = false;
        return -1;
    }

    const float cx = crosshairX(captureW);
    const float cy = crosshairY(captureH);
    // The captured square is the FOV. The valid targeting circle is therefore
    // its inscribed radius, independent of stale persisted capture values.
    const float fov = std::max(1.0f, std::min(captureW, captureH) * 0.5f);
    const float confThreshold = static_cast<float>(settings.confidenceThreshold) / 100.0f;

    // Prefer spatial continuity with the last lock, then fall back to the
    // closest valid aim point. This prevents rapid target switching when two
    // boxes overlap or model output ordering changes between frames.
    int best = -1;
    float bestDist = fov + 1.0f;
    float bestConf = 0.0f;
    // Allow a locked target to travel meaningfully between fresh detections.
    // The old 30%-radius gate treated fast lateral motion as a new target and
    // repeatedly reintroduced the acquisition delay.
    float bestLockDistance = std::max(40.0f, fov * 0.42f);
    bool foundContinuousTarget = false;

    for (size_t i = 0; i < detections.size(); ++i)
    {
        const Detection& d = detections[i];
        if (d.confidence < confThreshold)
            continue;

        const ResolvedAimPoint candidate = resolveAimPoint(
            d, settings.aimZone, settings.aimOffsetX, settings.aimOffsetY);
        const float candidateX = candidate.x;
        const float candidateY = candidate.y;
        if (!std::isfinite(candidateX) || !std::isfinite(candidateY))
            continue;
        const float dx = candidateX - cx;
        const float dy = candidateY - cy;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > fov)
            continue;

        const float lockDx = candidateX - m_lockX;
        const float lockDy = candidateY - m_lockY;
        const float lockDistance = std::sqrt(lockDx * lockDx + lockDy * lockDy);
        if (m_hasLock && lockDistance <= bestLockDistance)
        {
            foundContinuousTarget = true;
            bestLockDistance = lockDistance;
            bestDist = dist;
            bestConf = d.confidence;
            best = static_cast<int>(i);
        }
        else if (!foundContinuousTarget &&
                 (best < 0 || dist < bestDist - 0.01f ||
                  (std::abs(dist - bestDist) <= 0.01f && d.confidence > bestConf)))
        {
            bestDist = dist;
            bestConf = d.confidence;
            best = static_cast<int>(i);
        }
    }

    if (best < 0)
    {
        // Detectors occasionally miss a single frame during animation. Keep
        // spatial lock history briefly (without sending stale movement) so a
        // returning target resumes immediately instead of paying the complete
        // acquisition/filter warm-up delay again.
        if (m_hasLock && m_confirmFrames >= 2 && ++m_missedFrames <= 2)
        {
            m_smoothDx *= 0.35f;
            m_smoothDy *= 0.35f;
            m_fractionalX = m_fractionalY = 0.0f;
            return -1;
        }
        m_hasLock = false;
        m_confirmFrames = 0;
        m_missedFrames = 0;
        m_smoothDx = 0.0f;
        m_smoothDy = 0.0f;
        m_fractionalX = m_fractionalY = 0.0f;
        m_filterInitialized = false;
        return -1;
    }

    const Detection& target = detections[static_cast<size_t>(best)];
    m_missedFrames = 0;

    // Aim point: semantic zone plus direct user-controlled pixel offsets.
    const ResolvedAimPoint aimPoint = resolveAimPoint(
        target, settings.aimZone, settings.aimOffsetX, settings.aimOffsetY);
    const float measuredAimX = aimPoint.x;
    const float measuredAimY = aimPoint.y;
    m_confirmFrames = foundContinuousTarget ? (m_confirmFrames + 1) : 1;
    m_lockX = measuredAimX;
    m_lockY = measuredAimY;
    m_hasLock = true;
    m_lockedIndex = best;

    // Stabilize detector box jitter at the source while keeping the response
    // adaptive and fast. At the default smoothing this follows about 75% of a
    // target-position change every fresh frame, instead of adding a long EMA
    // tail to the mouse output.
    if (!foundContinuousTarget || !m_filterInitialized)
    {
        m_filteredAimX = measuredAimX;
        m_filteredAimY = measuredAimY;
        m_filterInitialized = true;
    }
    else
    {
        const float smooth = std::clamp(settings.smoothing, 0.0f, 0.95f);
        const float speedBoost = std::clamp(settings.trackingSpeed, 1, 300) / 300.0f;
        const float residualX = measuredAimX - m_filteredAimX;
        const float residualY = measuredAimY - m_filteredAimY;
        const float targetMotion = std::sqrt(residualX * residualX + residualY * residualY);
        const float baseAlpha = std::clamp(0.86f - smooth * 0.22f + speedBoost * 0.10f,
                                           0.66f, 0.90f);
        // Sub-pixel/box-edge noise uses the stable base filter. Once the
        // detected aim point genuinely moves, rapidly approach a near-direct
        // response so lateral character movement is not visibly trailed.
        const float motionBlend = std::clamp((targetMotion - 0.75f) / 6.0f, 0.0f, 1.0f);
        const float positionAlpha = baseAlpha + (0.98f - baseAlpha) * motionBlend;
        m_filteredAimX += residualX * positionAlpha;
        m_filteredAimY += residualY * positionAlpha;
    }

    // Confirm once before moving. Two fresh frames reject one-frame false
    // positives without the perceptible four-frame acquisition delay.
    constexpr int requiredStableFrames = 2;
    if (m_confirmFrames < requiredStableFrames)
    {
        m_smoothDx = 0.0f;
        m_smoothDy = 0.0f;
        return best;
    }

    float dx = m_filteredAimX - cx;
    float dy = m_filteredAimY - cy;
    const float dist = std::sqrt(dx * dx + dy * dy);

    // Deadzone: within a few px of the aim point we stop.
    if (dist < settings.deadzone)
    {
        m_smoothDx = 0.0f;
        m_smoothDy = 0.0f;
        m_fractionalX = m_fractionalY = 0.0f;
        m_lockedIndex = best;
        return best;
    }

    // Normalize direction.
    const float inv = 1.0f / dist;
    float dirX = dx * inv;
    float dirY = dy * inv;

    // Base step = full distance * speed gain, capped by maxPixelsPerTick.
    const float gain = speedGain(settings.trackingSpeed);
    float step = dist * gain;
    step = std::min(step, settings.maxPixelsPerTick);

    // Overshoot dampening: if the previous move was opposite to the current
    // error direction (we flew past), cut the step hard.
    const float dotPrev = m_smoothDx * dirX + m_smoothDy * dirY;
    if (dotPrev < -0.5f)
    {
        step *= 0.35f; // we overshot - back off
    }

    // Distance dampening near the target.
    step *= dampFactor(dist, static_cast<float>(settings.trackingDamp), fov);

    // A light output filter absorbs single-frame direction changes. Most
    // jitter is already removed from the measured target point above, so this
    // stage can stay responsive even with the user's existing settings.
    const float smooth = std::clamp(settings.smoothing, 0.0f, 0.95f);
    const float speedBoost = std::clamp(settings.trackingSpeed, 1, 300) / 300.0f;
    const float baseOutputAlpha = std::clamp(0.90f - smooth * 0.18f + speedBoost * 0.08f,
                                             0.72f, 0.94f);
    const float responseBlend = std::clamp((dist - settings.deadzone) / 18.0f, 0.0f, 1.0f);
    const float alpha = baseOutputAlpha + (0.98f - baseOutputAlpha) * responseBlend;
    const float newDx = dirX * step;
    const float newDy = dirY * step;
    m_smoothDx = m_smoothDx * (1.0f - alpha) + newDx * alpha;
    m_smoothDy = m_smoothDy * (1.0f - alpha) + newDy * alpha;

    // Sensitivity multiplier.
    const float sens = std::clamp(settings.mouseSensitivityPercent, 1, 400) / 100.0f;
    const float requestedX = m_smoothDx * sens + m_fractionalX;
    const float requestedY = m_smoothDy * sens + m_fractionalY;
    int outDx = static_cast<int>(std::lround(requestedX));
    int outDy = static_cast<int>(std::lround(requestedY));
    m_fractionalX = requestedX - static_cast<float>(outDx);
    m_fractionalY = requestedY - static_cast<float>(outDy);

    m_lastDx = static_cast<float>(outDx);
    m_lastDy = static_cast<float>(outDy);

    if (m_input)
        m_input->moveRelative(outDx, outDy);

    m_lockedIndex = best;
    return best;
}

} // namespace ua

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
    const bool enhancedNow = settings.enhancedLowFov;
    const bool flipped = enhancedNow != m_settings.enhancedLowFov;
    m_settings.enhancedLowFov = enhancedNow;
    m_settings.lockFov = settings.fovSize;
    m_settings.debugLogging = settings.debugDetectionLogging;
    m_hasSettings = true;
    if (flipped)
        resetTracks();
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

void AimController::resetTracks()
{
    m_tracks.clear();
    m_nextTrackId = 1;
    m_frame = 0;
    m_currentTrackId = -1;
    m_prevMoveSlot = -1;
    m_lastConfirmed.clear();
    m_summary = TrackSummary{};
}

void AimController::reset()
{
    m_lockedIndex.store(-1);
    m_lockedSlot = -1;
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
        recenterStick();
        m_lockedSlot = -1;
        resetTracks();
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
        recenterStick();
        m_lockedSlot = -1;
        resetTracks();
        m_confirmFrames = 0;
        m_missedFrames = 0;
        m_fractionalX = m_fractionalY = 0.0f;
        m_filterInitialized = false;
        return -1;
    }
    if (!holdKeyActive(settings))
    {
        m_hasLock = false;
        recenterStick();
        m_lockedSlot = -1;
        resetTracks();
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
    const float contextFov = std::max(1.0f, std::min(captureW, captureH) * 0.5f);
    const float confThreshold = static_cast<float>(settings.confidenceThreshold) / 100.0f;

    const bool wasAiming = (m_lockedSlot >= 0);
    int result = -1;
    if (settings.enhancedLowFov)
    {
        // Lock FOV stays user-sized; only the capture (context) grows.
        const int lock = std::clamp(settings.lockFov, 1, std::max(captureW, captureH));
        result = tickEnhanced(detections, captureW, captureH, settings, cx, cy,
                              lock, confThreshold);
    }
    else
    {
        result = tickLegacy(detections, captureW, captureH, settings, cx, cy,
                            contextFov, confThreshold);
    }
    // Lost the target mid-track with no move emitted: recenter so a
    // velocity-style back end (gamepad stick) doesn't keep drifting.
    if (result < 0 && wasAiming)
    {
        m_lockedSlot = -1;
        recenterStick();
    }
    return result;
}

int AimController::tickLegacy(const std::vector<Detection>& detections, int captureW, int captureH,
                              const LiveSettings& settings, float cx, float cy, float contextFov,
                              float confThreshold)
{
    (void)captureW;
    (void)captureH;

    // Closest-to-crosshair wins, every tick. No sticky continuity gate: the
    // old proximity lock kept pulling toward a stale target when two enemies
    // stood close together, leaving the crosshair stranded between them.
    int best = -1;
    float bestDist = contextFov + 1.0f;
    float bestConf = 0.0f;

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
        if (dist > contextFov)
            continue;

        if (best < 0 || dist < bestDist - 0.01f ||
            (std::abs(dist - bestDist) <= 0.01f && d.confidence > bestConf))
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
        m_lockedSlot = -1;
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
    m_lockedSlot = best;

    // Aim point: semantic zone plus direct user-controlled pixel offsets.
    const ResolvedAimPoint aimPoint = resolveAimPoint(
        target, settings.aimZone, settings.aimOffsetX, settings.aimOffsetY);
    const float measuredAimX = aimPoint.x;
    const float measuredAimY = aimPoint.y;
    // Same detection slot as last tick keeps the filter warm; anything else
    // snaps to the new target so smoothing never drags between two enemies.
    const bool sameTarget = (best == m_lockedSlot);
    m_confirmFrames = sameTarget ? (m_confirmFrames + 1) : 1;
    m_lockX = measuredAimX;
    m_lockY = measuredAimY;
    m_hasLock = true;
    m_lockedIndex = best;

    // Stabilize detector box jitter at the source while keeping the response
    // adaptive and fast. At the default smoothing this follows about 75% of a
    // target-position change every fresh frame, instead of adding a long EMA
    // tail to the mouse output.
    if (!sameTarget || !m_filterInitialized)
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

    emitMove(m_filteredAimX, m_filteredAimY, cx, cy, contextFov, settings);

    m_lockedIndex = best;
    return best;
}

void AimController::emitMove(float targetX, float targetY, float cx, float cy,
                             float refFov, const LiveSettings& settings)
{
    float dx = targetX - cx;
    float dy = targetY - cy;
    const float dist = std::sqrt(dx * dx + dy * dy);

    // Deadzone: within a few px of the aim point we stop. Recenter
    // explicitly: velocity-style back ends (gamepad stick) hold their last
    // deflection otherwise and drift forever, fighting the real mouse.
    // Mouse back ends ignore (0,0), so this is free for them.
    if (dist < settings.deadzone)
    {
        m_smoothDx = 0.0f;
        m_smoothDy = 0.0f;
        m_fractionalX = m_fractionalY = 0.0f;
        recenterStick();
        return;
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
    step *= dampFactor(dist, static_cast<float>(settings.trackingDamp), refFov);

    // A light output filter absorbs single-frame direction changes.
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
}

int AimController::tickEnhanced(const std::vector<Detection>& detections, int captureW, int captureH,
                                const LiveSettings& settings, float cx, float cy, int lockFov,
                                float confThreshold)
{
    using namespace lowfov;
    const Params& p = m_enhancedParams;
    const bool debug = settings.debugLogging;
    ++m_frame;

    const float margin = edgeMargin(lockFov);

    m_lastConfirmed.assign(detections.size(), 0);

    // ---- Associate detections to tracks ----
    std::vector<char> matched(detections.size(), 0);
    for (Track& t : m_tracks)
    {
        int bestDet = -1;
        float bestDist = 0.0f;
        for (size_t i = 0; i < detections.size(); ++i)
        {
            if (matched[i] || detections[i].confidence < confThreshold)
                continue;
            if (!sameTrack(t.box, detections[i], p))
                continue;
            const float d = centerDistance(t.box, detections[i]);
            if (bestDet < 0 || d < bestDist)
            {
                bestDet = static_cast<int>(i);
                bestDist = d;
            }
        }
        if (bestDet >= 0)
        {
            const Detection& d = detections[static_cast<size_t>(bestDet)];
            matched[static_cast<size_t>(bestDet)] = 1;
            const ResolvedAimPoint pt = resolveAimPoint(
                d, settings.aimZone, settings.aimOffsetX, settings.aimOffsetY);

            // Stability inputs from frame-to-frame deltas.
            const float jump = std::sqrt((pt.x - t.tx) * (pt.x - t.tx) +
                                         (pt.y - t.ty) * (pt.y - t.ty));
            const float oldArea = std::max(1.0f, boxArea(t.box));
            const float newArea = std::max(1.0f, boxArea(d));
            const float sizeCh = std::abs(newArea - oldArea) / oldArea;
            const float gate = std::max(16.0f, 0.4f * std::sqrt(oldArea));
            const float spatial = std::clamp(1.0f - jump / gate, 0.0f, 1.0f);
            const float sizeC = std::clamp(1.0f - sizeCh * 1.5f, 0.0f, 1.0f);
            const float confC = std::clamp(1.0f - std::abs(d.confidence - t.avgConf) * 2.0f,
                                           0.0f, 1.0f);
            const float persist = std::clamp(t.totalHits / 3.0f, 0.0f, 1.0f);
            t.stability = 0.35f * persist + 0.30f * spatial + 0.25f * sizeC + 0.10f * confC;

            t.box = d;
            t.tx = pt.x;
            t.ty = pt.y;
            t.conf = d.confidence;
            t.avgConf += (d.confidence - t.avgConf) * 0.5f;
            t.trunc = truncationFlags(d, captureW, captureH, margin);
            t.area = areaRatio(d, captureW, captureH);
            t.totalHits++;
            t.recent = ((t.recent << 1) | 1) & 0x7;
            t.missed = 0;
            t.lastFrame = m_frame;
        }
        else
        {
            t.missed++;
            t.recent = (t.recent << 1) & 0x7;
        }
    }

    // ---- Spawn tracks for unmatched detections ----
    for (size_t i = 0; i < detections.size(); ++i)
    {
        if (matched[i] || detections[i].confidence < confThreshold)
            continue;
        const Detection& d = detections[i];
        const ResolvedAimPoint pt = resolveAimPoint(
            d, settings.aimZone, settings.aimOffsetX, settings.aimOffsetY);
        Track t;
        t.id = m_nextTrackId++;
        t.box = d;
        t.tx = pt.x;
        t.ty = pt.y;
        t.conf = d.confidence;
        t.avgConf = d.confidence;
        t.firstFrame = m_frame;
        t.lastFrame = m_frame;
        t.totalHits = 1;
        t.recent = 0x1;
        t.trunc = truncationFlags(d, captureW, captureH, margin);
        t.area = areaRatio(d, captureW, captureH);
        t.stability = 0.35f; // one sighting: persistence only
        m_tracks.push_back(t);
        if (debug)
            Logger::debug("lowfov: track " + std::to_string(t.id) + " spawned conf=" +
                          std::to_string(d.confidence));
    }

    // ---- Drop lost / collapsed tracks ----
    int confirmedCount = 0;
    for (auto it = m_tracks.begin(); it != m_tracks.end();)
    {
        const bool confirmed = trackConfirmed(*it, p);
        if (confirmed)
            confirmedCount++;
        if (it->missed > p.maxMissed)
        {
            if (debug)
                Logger::debug("lowfov: track " + std::to_string(it->id) + " lost (TRACK_LOST)");
            if (it->id == m_currentTrackId)
                m_currentTrackId = -1;
            it = m_tracks.erase(it);
        }
        else if (confirmed && it->totalHits >= 3 && it->stability < p.minStability)
        {
            if (debug)
                Logger::debug("lowfov: track " + std::to_string(it->id) + " dropped (UNSTABLE score=" +
                              std::to_string(it->stability) + ")");
            if (it->id == m_currentTrackId)
                m_currentTrackId = -1;
            it = m_tracks.erase(it);
        }
        else
        {
            ++it;
        }
    }

    // ---- Flag confirmed detections for the pipeline/overlay ----
    for (size_t i = 0; i < detections.size(); ++i)
    {
        if (!matched[i])
            continue;
        for (const Track& t : m_tracks)
        {
            if (t.lastFrame == m_frame && std::abs(t.box.x - detections[i].x) < 0.001f &&
                std::abs(t.box.y - detections[i].y) < 0.001f && trackConfirmed(t, p))
            {
                m_lastConfirmed[i] = 1;
                break;
            }
        }
    }

    // ---- Select: confirmed + inside lock FOV, hysteresis keeps current ----
    int bestDet = -1;
    int bestTrack = -1;
    float bestScore = 0.0f;
    for (const Track& t : m_tracks)
    {
        if (!trackConfirmed(t, p))
            continue;
        if (!pointInLockFov(t.tx, t.ty, lockFov, captureW, captureH))
            continue; // inside AI context but outside the real lock FOV: never select
        const float dx = t.tx - cx;
        const float dy = t.ty - cy;
        const float dist = std::sqrt(dx * dx + dy * dy);
        float score = dist - 40.0f * t.conf - 25.0f * t.stability;
        if (t.id == m_currentTrackId)
            score -= p.hysteresisPx; // keep the current target unless clearly beaten
        if (bestTrack < 0 || score < bestScore)
        {
            bestScore = score;
            bestTrack = t.id;
            bestDet = -1;
            // Map back to this frame's detection index for the UI highlight.
            for (size_t i = 0; i < detections.size(); ++i)
            {
                if (matched[i] && std::abs(detections[i].x - t.box.x) < 0.001f &&
                    std::abs(detections[i].y - t.box.y) < 0.001f)
                {
                    bestDet = static_cast<int>(i);
                    break;
                }
            }
        }
    }

    m_summary.tracks = static_cast<int>(m_tracks.size());
    m_summary.confirmed = confirmedCount;

    if (bestTrack < 0 || bestDet < 0)
    {
        // Coast briefly on a live track without sending stale movement,
        // mirroring the legacy miss behavior.
        m_smoothDx *= 0.35f;
        m_smoothDy *= 0.35f;
        m_fractionalX = m_fractionalY = 0.0f;
        m_lockedSlot = -1;
        m_summary.lockedTrackId = -1;
        return -1;
    }

    if (bestTrack != m_currentTrackId && debug)
        Logger::debug("lowfov: select track " + std::to_string(bestTrack) +
                      (m_currentTrackId >= 0 ? " (switch)" : " (acquire)"));
    m_currentTrackId = bestTrack;
    m_summary.lockedTrackId = bestTrack;

    const Track* sel = nullptr;
    for (const Track& t : m_tracks)
        if (t.id == bestTrack)
        {
            sel = &t;
            break;
        }
    if (!sel)
        return -1;

    // Snap the position filter on target change; otherwise glide.
    const bool newTarget = (bestDet != m_prevMoveSlot) || !m_filterInitialized;
    m_prevMoveSlot = bestDet;
    if (newTarget)
    {
        m_filteredAimX = sel->tx;
        m_filteredAimY = sel->ty;
        m_filterInitialized = true;
    }
    else
    {
        m_filteredAimX += (sel->tx - m_filteredAimX) * 0.85f;
        m_filteredAimY += (sel->ty - m_filteredAimY) * 0.85f;
    }

    emitMove(m_filteredAimX, m_filteredAimY, cx, cy, lockFov * 0.5f, settings);

    m_lockX = sel->tx;
    m_lockY = sel->ty;
    m_hasLock = true;
    m_lockedSlot = bestDet;
    m_lockedIndex = bestDet;
    return bestDet;
}

} // namespace ua

#pragma once

#include "core/config.h"
#include "core/detection.h"

#include <algorithm>

namespace ua
{

struct ResolvedAimPoint
{
    float x = 0.0f;
    float y = 0.0f;
};

inline float aimZoneHeightRatio(int zone)
{
    // Deliberately separated landmarks so changing zones is immediately
    // visible even on relatively short detection boxes.
    static constexpr float ratios[] = { 0.11f, 0.32f, 0.58f };
    return ratios[std::clamp(zone, 0, 2)];
}

inline ResolvedAimPoint resolveAimPoint(const Detection& detection, const Settings& settings)
{
    return {
        detection.centerX() + static_cast<float>(settings.aimOffsetX),
        detection.y + detection.height * aimZoneHeightRatio(settings.aimZone) +
            static_cast<float>(settings.aimOffsetY)
    };
}

inline ResolvedAimPoint resolveAimPoint(const Detection& detection, int zone,
                                        int offsetX, int offsetY)
{
    return {
        detection.centerX() + static_cast<float>(offsetX),
        detection.y + detection.height * aimZoneHeightRatio(zone) +
            static_cast<float>(offsetY)
    };
}

} // namespace ua

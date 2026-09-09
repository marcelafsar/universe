#pragma once

#include <cstdint>
#include <vector>
#include <string>

namespace ua
{

enum class ClassId : int
{
    Enemy = 0,
    Unknown = -1
};

// One detected object, in capture-frame pixel coordinates
// (relative to the captured region, origin top-left).
struct Detection
{
    float x      = 0.0f; // left
    float y      = 0.0f; // top
    float width  = 0.0f;
    float height = 0.0f;
    float confidence = 0.0f;
    int   classId = 0;
    // Enhanced low-FOV tracker verdict. True for the legacy path and for
    // confirmed tracks; false for fresh/unstable detections the enhanced
    // path does not trust yet. Only affects tinting/selection, never geometry.
    bool  confirmed = true;

    float centerX() const { return x + width * 0.5f; }
    float centerY() const { return y + height * 0.5f; }
    float distanceTo(float px, float py) const;
};

std::vector<Detection> nms(const std::vector<Detection>& input, float iouThreshold);

} // namespace ua

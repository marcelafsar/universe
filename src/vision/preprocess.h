#pragma once

#include "core/frame.h"

#include <vector>
#include <cstdint>

namespace ua
{

// Preprocessed model input: float RGB, CHW layout, NCHW tensor.
struct TensorBuffer
{
    std::vector<float> data; // size = 3 * H * W
    int channels = 3;
    int height = 640;
    int width = 640;

    // Letterbox mapping info, used to map detections back to the capture frame.
    float scale = 1.0f;       // scale applied to source pixels
    float padX = 0.0f;        // left padding in model pixels
    float padY = 0.0f;        // top padding in model pixels
    int srcWidth = 0;
    int srcHeight = 0;
};

// Converts a BGRA8 capture frame into a letterboxed RGB CHW float tensor.
// Pads with the classic YOLO gray (114) so aspect ratios are preserved, then
// normalizes all model input values to 0..1.
void preprocessFrame(const Frame& frame, int modelW, int modelH, TensorBuffer& out,
                     bool fastResize = false);

// Convenience wrapper for callers that do not need to reuse an allocation.
TensorBuffer preprocessFrame(const Frame& frame, int modelW, int modelH);

} // namespace ua

#pragma once

#include "core/detection.h"
#include "vision/preprocess.h"

#include <vector>

namespace ua
{

// Decodes the model's raw output tensor into detections in capture-frame
// pixel coordinates.
//
// Supported output formats:
//   1. [1, N, 6] end-to-end NMS (YOLO export with nms=true):
//        row = [x1, y1, x2, y2, confidence, classId]  (model pixel space)
//   2. [1, 4+Nc, N] raw grid (YOLOv8 classic):
//        row = [cx, cy, w, h, cls0..clsN-1]           (normalized 0..1)
//
// The reference model best.onnx uses format 1 (output0 = [1,300,6]).
std::vector<Detection> postprocess(
    const float* rawOutput,
    size_t outputCount,
    const TensorBuffer& preprocessed,
    float confidenceThreshold,
    float iouThreshold);

// Maps a point from model-pixel space back into capture-frame pixels.
void mapBackToSource(const TensorBuffer& preprocessed, float& x, float& y);

} // namespace ua

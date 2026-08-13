#include "vision/postprocess.h"

#include <algorithm>
#include <cmath>

namespace ua
{

void mapBackToSource(const TensorBuffer& preprocessed, float& x, float& y)
{
    x = (x - preprocessed.padX) / preprocessed.scale;
    y = (y - preprocessed.padY) / preprocessed.scale;
}

std::vector<Detection> postprocess(
    const float* rawOutput,
    size_t outputCount,
    const TensorBuffer& preprocessed,
    float confidenceThreshold,
    float iouThreshold)
{
    std::vector<Detection> detections;
    if (!rawOutput || outputCount == 0)
        return detections;

    // Detect format: 6 values per row = end-to-end NMS [x1,y1,x2,y2,conf,cls].
    const bool endToEnd = (outputCount % 6 == 0) && (outputCount / 6 <= 1000);

    if (endToEnd)
    {
        const size_t rows = outputCount / 6;
        for (size_t i = 0; i < rows; ++i)
        {
            const float* row = rawOutput + i * 6;
            const float x1 = row[0];
            const float y1 = row[1];
            const float x2 = row[2];
            const float y2 = row[3];
            const float conf = row[4];
            const int cls = static_cast<int>(row[5]);

            if (!std::isfinite(conf) || conf < confidenceThreshold || conf > 1.0001f || cls < 0)
                continue;
            if (x2 <= x1 || y2 <= y1)
                continue;

            Detection d;
            d.x = x1;
            d.y = y1;
            d.width = x2 - x1;
            d.height = y2 - y1;
            d.confidence = conf;
            d.classId = cls;

            // Model pixel space -> capture frame pixels.
            mapBackToSource(preprocessed, d.x, d.y);
            const float bx2 = (x2 - preprocessed.padX) / preprocessed.scale;
            const float by2 = (y2 - preprocessed.padY) / preprocessed.scale;
            d.width = bx2 - d.x;
            d.height = by2 - d.y;

            // Reject corrupt/out-of-frame coordinates before they can reach
            // the input controller. Clamp partial boxes to the capture.
            const float left = std::clamp(d.x, 0.0f, static_cast<float>(preprocessed.srcWidth));
            const float top = std::clamp(d.y, 0.0f, static_cast<float>(preprocessed.srcHeight));
            const float right = std::clamp(d.x + d.width, 0.0f, static_cast<float>(preprocessed.srcWidth));
            const float bottom = std::clamp(d.y + d.height, 0.0f, static_cast<float>(preprocessed.srcHeight));
            d.x = left;
            d.y = top;
            d.width = right - left;
            d.height = bottom - top;

            if (!std::isfinite(d.x) || !std::isfinite(d.y) ||
                !std::isfinite(d.width) || !std::isfinite(d.height) ||
                d.width <= 1.0f || d.height <= 1.0f)
                continue;

            detections.push_back(d);
        }
    }
    else
    {
        // Raw grid format [1, 4+Nc, N]: each candidate column is
        // [cx, cy, w, h, cls0, cls1, ...] normalized to 0..1.
        const size_t candidates = outputCount; // N is the last dimension
        if (candidates < 1)
            return detections;

        // Determine per-candidate stride by searching for the first candidate
        // with 4+Nc columns; we use the fact that outputCount is N * (4+Nc).
        // Try common class counts; fall back to treating output as 4+Nc per row.
        // For robustness we scan columns: (4+Nc) divides outputCount.
        size_t stride = 0;
        for (size_t s = 5; s <= 512; ++s)
        {
            if (outputCount % s == 0)
            {
                stride = s;
                break;
            }
        }
        if (stride == 0)
            stride = 6;

        const size_t n = outputCount / stride;
        for (size_t i = 0; i < n; ++i)
        {
            const float* row = rawOutput + i * stride;
            const float cx = row[0];
            const float cy = row[1];
            const float w = row[2];
            const float h = row[3];

            int bestClass = -1;
            float bestScore = 0.0f;
            for (size_t c = 4; c < stride; ++c)
            {
                if (row[c] > bestScore)
                {
                    bestScore = row[c];
                    bestClass = static_cast<int>(c - 4);
                }
            }
            if (bestClass < 0 || bestScore < confidenceThreshold)
                continue;

            Detection d;
            d.x = (cx - w * 0.5f) * preprocessed.srcWidth;
            d.y = (cy - h * 0.5f) * preprocessed.srcHeight;
            d.width = w * preprocessed.srcWidth;
            d.height = h * preprocessed.srcHeight;
            d.confidence = bestScore;
            d.classId = bestClass;
            detections.push_back(d);
        }
    }

    return nms(detections, iouThreshold);
}

} // namespace ua

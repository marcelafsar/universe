#include "core/detection.h"

#include <algorithm>
#include <cmath>

namespace ua
{

float Detection::distanceTo(float px, float py) const
{
    const float dx = centerX() - px;
    const float dy = centerY() - py;
    return std::sqrt(dx * dx + dy * dy);
}

float iou(const Detection& a, const Detection& b)
{
    const float x1 = std::max(a.x, b.x);
    const float y1 = std::max(a.y, b.y);
    const float x2 = std::min(a.x + a.width, b.x + b.width);
    const float y2 = std::min(a.y + a.height, b.y + b.height);

    const float inter = std::max(0.0f, x2 - x1) * std::max(0.0f, y2 - y1);
    if (inter <= 0.0f)
        return 0.0f;

    const float areaA = a.width * a.height;
    const float areaB = b.width * b.height;
    const float uni = areaA + areaB - inter;
    return uni > 0.0f ? inter / uni : 0.0f;
}

std::vector<Detection> nms(const std::vector<Detection>& input, float iouThreshold)
{
    std::vector<Detection> result;
    result.reserve(input.size());

    std::vector<size_t> order(input.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;

    // Sort by confidence, descending.
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return input[a].confidence > input[b].confidence;
    });

    std::vector<bool> suppressed(input.size(), false);

    for (size_t i = 0; i < order.size(); ++i)
    {
        if (suppressed[i])
            continue;
        const Detection& current = input[order[i]];
        result.push_back(current);

        for (size_t j = i + 1; j < order.size(); ++j)
        {
            if (suppressed[j])
                continue;
            if (current.classId != input[order[j]].classId)
                continue;
            if (iou(current, input[order[j]]) > iouThreshold)
                suppressed[j] = true;
        }
    }
    return result;
}

} // namespace ua

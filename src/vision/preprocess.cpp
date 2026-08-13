#include "vision/preprocess.h"

#include <algorithm>
#include <cmath>

namespace ua
{

namespace
{

struct AxisSample
{
    int low = 0;
    int high = 0;
    int nearest = 0;
    float fraction = 0.0f;
};

struct ResizeMap
{
    int srcW = 0;
    int srcH = 0;
    int dstW = 0;
    int dstH = 0;
    std::vector<AxisSample> x;
    std::vector<AxisSample> y;

    void update(int sourceW, int sourceH, int resizedW, int resizedH, float scale)
    {
        if (srcW == sourceW && srcH == sourceH && dstW == resizedW && dstH == resizedH)
            return;
        srcW = sourceW;
        srcH = sourceH;
        dstW = resizedW;
        dstH = resizedH;
        x.resize(static_cast<size_t>(dstW));
        y.resize(static_cast<size_t>(dstH));

        const auto fillAxis = [scale](std::vector<AxisSample>& axis, int sourceSize) {
            for (int i = 0; i < static_cast<int>(axis.size()); ++i)
            {
                const float source = std::clamp((i + 0.5f) / scale - 0.5f,
                                                0.0f, static_cast<float>(sourceSize - 1));
                AxisSample& sample = axis[static_cast<size_t>(i)];
                sample.low = static_cast<int>(source);
                sample.high = std::min(sample.low + 1, sourceSize - 1);
                sample.fraction = source - sample.low;
                sample.nearest = std::clamp(static_cast<int>(source + 0.5f), 0, sourceSize - 1);
            }
        };
        fillAxis(x, srcW);
        fillAxis(y, srcH);
    }
};

} // namespace

void preprocessFrame(const Frame& frame, int modelW, int modelH, TensorBuffer& out, bool fastResize)
{
    out.channels = 3;
    out.width = modelW;
    out.height = modelH;
    out.srcWidth = frame.width;
    out.srcHeight = frame.height;

    if (frame.empty() || modelW <= 0 || modelH <= 0)
    {
        out.data.clear();
        return;
    }

    // The reference Ultralytics model begins with Cast -> Conv and contains
    // no input normalization node. It therefore expects RGB floats in 0..1.
    const size_t tensorSize = static_cast<size_t>(3) * modelW * modelH;
    const bool needsPadding = static_cast<int64_t>(frame.width) * modelH !=
                              static_cast<int64_t>(frame.height) * modelW;
    if (needsPadding)
        out.data.assign(tensorSize, 114.0f / 255.0f);
    else
        out.data.resize(tensorSize);
    const size_t planeSize = static_cast<size_t>(modelW) * modelH;

    // The normal configuration captures a model-sized FOV. Convert it directly
    // instead of paying for a full frame of bilinear sampling.
    if (frame.width == modelW && frame.height == modelH)
    {
        out.scale = 1.0f;
        out.padX = 0.0f;
        out.padY = 0.0f;
        for (int y = 0; y < modelH; ++y)
        {
            for (int x = 0; x < modelW; ++x)
            {
                const size_t pixel = static_cast<size_t>(y) * modelW + x;
                const uint8_t* bgra = frame.at(x, y);
                out.data[pixel] = static_cast<float>(bgra[2]) / 255.0f;
                out.data[planeSize + pixel] = static_cast<float>(bgra[1]) / 255.0f;
                out.data[planeSize * 2 + pixel] = static_cast<float>(bgra[0]) / 255.0f;
            }
        }
        return;
    }

    // Letterbox: fit the source inside the model size preserving aspect ratio.
    const float scale = std::min(static_cast<float>(modelW) / frame.width,
                                 static_cast<float>(modelH) / frame.height);
    const int newW = static_cast<int>(std::round(frame.width * scale));
    const int newH = static_cast<int>(std::round(frame.height * scale));
    const float padX = (modelW - newW) * 0.5f;
    const float padY = (modelH - newH) * 0.5f;

    out.scale = scale;
    out.padX = padX;
    out.padY = padY;
    const int padLeft = static_cast<int>(padX);
    const int padTop = static_cast<int>(padY);

    thread_local ResizeMap resizeMap;
    resizeMap.update(frame.width, frame.height, newW, newH, scale);

    // Precomputed sampling coordinates remove divisions and clamps from the
    // hot pixel loop while keeping writes deterministic and cache friendly.
    const auto processRow = [&](int my)
    {
        const AxisSample& ys = resizeMap.y[static_cast<size_t>(my)];
        const float fy = ys.fraction;
        const uint8_t* sourceRow0 = frame.data.data() + static_cast<size_t>(ys.low) * frame.pitchBytes();
        const uint8_t* sourceRow1 = frame.data.data() + static_cast<size_t>(ys.high) * frame.pitchBytes();
        const uint8_t* nearestRow = frame.data.data() + static_cast<size_t>(ys.nearest) * frame.pitchBytes();
        constexpr float inv255 = 1.0f / 255.0f;
        for (int mx = 0; mx < newW; ++mx)
        {
            const AxisSample& xs = resizeMap.x[static_cast<size_t>(mx)];
            const int tx = mx + padLeft;
            const int ty = my + padTop;

            // Write directly into NCHW/CHW memory. This avoids the previous
            // full-size HWC staging buffer and its second conversion pass.
            const size_t pixel = static_cast<size_t>(ty) * modelW + tx;
            if (fastResize)
            {
                const uint8_t* nearest = nearestRow + static_cast<size_t>(xs.nearest) * 4;
                out.data[pixel] = nearest[2] * inv255;
                out.data[planeSize + pixel] = nearest[1] * inv255;
                out.data[planeSize * 2 + pixel] = nearest[0] * inv255;
                continue;
            }

            const float fx = xs.fraction;
            const uint8_t* p00 = sourceRow0 + static_cast<size_t>(xs.low) * 4;
            const uint8_t* p10 = sourceRow0 + static_cast<size_t>(xs.high) * 4;
            const uint8_t* p01 = sourceRow1 + static_cast<size_t>(xs.low) * 4;
            const uint8_t* p11 = sourceRow1 + static_cast<size_t>(xs.high) * 4;
            for (int rgb = 0; rgb < 3; ++rgb)
            {
                const int channel = 2 - rgb;
                const float top = p00[channel] + (p10[channel] - p00[channel]) * fx;
                const float bottom = p01[channel] + (p11[channel] - p01[channel]) * fx;
                out.data[static_cast<size_t>(rgb) * planeSize + pixel] =
                    (top + (bottom - top) * fy) * inv255;
            }
        }
    };

    for (int my = 0; my < newH; ++my) processRow(my);
}

TensorBuffer preprocessFrame(const Frame& frame, int modelW, int modelH)
{
    TensorBuffer out;
    preprocessFrame(frame, modelW, modelH, out, false);
    return out;
}

} // namespace ua

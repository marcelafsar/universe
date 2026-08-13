#pragma once

#include <cstdint>
#include <vector>
#include <atomic>

namespace ua
{

// BGRA8 frame, tightly packed rows (pitch = width * 4).
struct Frame
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> data; // BGRA, row-major
    uint64_t sequence = 0;     // monotonic capture counter

    bool empty() const { return data.empty() || width <= 0 || height <= 0; }
    size_t pitchBytes() const { return static_cast<size_t>(width) * 4; }
    uint8_t* at(int x, int y) { return data.data() + static_cast<size_t>(y) * pitchBytes() + static_cast<size_t>(x) * 4; }
    const uint8_t* at(int x, int y) const { return data.data() + static_cast<size_t>(y) * pitchBytes() + static_cast<size_t>(x) * 4; }
};

} // namespace ua

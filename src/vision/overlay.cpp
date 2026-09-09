#include "vision/overlay.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace ua
{

namespace
{

struct Pixel
{
    uint8_t b, g, r, a;
};

inline Pixel toPixel(uint32_t argb)
{
    Pixel p;
    p.a = static_cast<uint8_t>(argb >> 24);
    p.r = static_cast<uint8_t>(argb >> 16);
    p.g = static_cast<uint8_t>(argb >> 8);
    p.b = static_cast<uint8_t>(argb);
    return p;
}

inline Pixel blend(const Pixel& dst, const Pixel& src, float opacity)
{
    const float a = src.a / 255.0f * opacity;
    Pixel out;
    out.r = static_cast<uint8_t>(dst.r * (1 - a) + src.r * a);
    out.g = static_cast<uint8_t>(dst.g * (1 - a) + src.g * a);
    out.b = static_cast<uint8_t>(dst.b * (1 - a) + src.b * a);
    out.a = 255;
    return out;
}

void setPixel(Frame& f, int x, int y, const Pixel& c, float opacity)
{
    if (x < 0 || y < 0 || x >= f.width || y >= f.height)
        return;
    Pixel* dst = reinterpret_cast<Pixel*>(f.at(x, y));
    *dst = blend(*dst, c, opacity);
}

void drawRect(Frame& f, int x1, int y1, int x2, int y2, uint32_t argb, float opacity, int thickness)
{
    const Pixel c = toPixel(argb);
    for (int t = 0; t < thickness; ++t)
    {
        for (int x = x1; x <= x2; ++x)
        {
            setPixel(f, x, y1 + t, c, opacity);
            setPixel(f, x, y2 - t, c, opacity);
        }
        for (int y = y1; y <= y2; ++y)
        {
            setPixel(f, x1 + t, y, c, opacity);
            setPixel(f, x2 - t, y, c, opacity);
        }
    }
}

void drawCircle(Frame& f, int cx, int cy, int radius, uint32_t argb, float opacity)
{
    const Pixel c = toPixel(argb);
    const int r2 = radius * radius;
    for (int y = -radius; y <= radius; ++y)
    {
        const int dx = static_cast<int>(std::sqrt(static_cast<float>(r2 - y * y)));
        setPixel(f, cx + dx, cy + y, c, opacity);
        setPixel(f, cx - dx, cy + y, c, opacity);
    }
}

void drawLine(Frame& f, int x1, int y1, int x2, int y2, uint32_t argb, float opacity, int thickness)
{
    const int dx = std::abs(x2 - x1);
    const int dy = std::abs(y2 - y1);
    const int sx = x1 < x2 ? 1 : -1;
    const int sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;
    int x = x1, y = y1;

    const Pixel c = toPixel(argb);
    while (true)
    {
        for (int t = 0; t < thickness; ++t)
        {
            setPixel(f, x, y + t, c, opacity);
            setPixel(f, x + t, y, c, opacity);
        }
        if (x == x2 && y == y2)
            break;
        const int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}

} // namespace

// Crosshair backend for the debug preview: outline pass, then main pass,
// from the same shared geometry the overlay and UI preview consume.
void drawDisc(Frame& f, float cx, float cy, float radius, uint32_t argb, float opacity)
{
    const Pixel c = toPixel(argb);
    const int r = static_cast<int>(std::ceil(radius));
    const int x0 = static_cast<int>(std::floor(cx)) - r - 1;
    const int y0 = static_cast<int>(std::floor(cy)) - r - 1;
    for (int y = y0; y <= y0 + 2 * r + 2; ++y)
        for (int x = x0; x <= x0 + 2 * r + 2; ++x)
        {
            const float dx = (x + 0.5f) - cx;
            const float dy = (y + 0.5f) - cy;
            if (dx * dx + dy * dy <= radius * radius)
                setPixel(f, x, y, c, opacity);
        }
}

void drawThickRing(Frame& f, float cx, float cy, float radius, float width,
                   uint32_t argb, float opacity)
{
    const int passes = std::max(1, static_cast<int>(std::ceil(width)));
    for (int i = 0; i < passes; ++i)
        drawCircle(f, static_cast<int>(cx), static_cast<int>(cy),
                   std::max(1, static_cast<int>(std::round(radius)) + i - passes / 2),
                   argb, opacity);
}

void emitCrosshairFrame(Frame& f, const CrosshairGeometry& geo, float globalOpacity)
{
    for (const XHLine& line : geo.lines)
        drawLine(f, static_cast<int>(std::lround(line.x1)), static_cast<int>(std::lround(line.y1)),
                 static_cast<int>(std::lround(line.x2)), static_cast<int>(std::lround(line.y2)),
                 line.color, line.opacity * globalOpacity,
                 std::max(1, static_cast<int>(std::lround(line.width))));
    for (const XHRing& ring : geo.rings)
        drawThickRing(f, ring.cx, ring.cy, ring.radius, ring.width,
                      ring.color, ring.opacity * globalOpacity);
    for (const XHDot& dot : geo.dots)
        drawDisc(f, dot.cx, dot.cy, dot.radius, dot.color, dot.opacity * globalOpacity);
}

uint64_t overlayVisualKey(const Settings& settings, int captureW, int captureH)
{
    uint64_t key = 1469598103934665603ull;
    const auto mix = [&key](uint64_t value) {
        key ^= value;
        key *= 1099511628211ull;
    };
    // Lock FOV first: with a fixed 300 context the capture size never moves,
    // so this entry is what makes lock edits redraw immediately.
    mix(static_cast<uint64_t>(std::clamp(settings.fovSize, 10, 600)));
    mix(settings.showFovRing);
    mix(settings.enhancedLowFov);
    mix(settings.showContextWindowFov);
    mix(settings.showTargetBoxes);
    mix(settings.showTracerLines);
    mix(settings.showHeadDot);
    mix(static_cast<uint64_t>(settings.aimZone));
    mix(static_cast<uint64_t>(settings.aimOffsetX + 150));
    mix(static_cast<uint64_t>(settings.aimOffsetY + 150));
    mix(static_cast<uint64_t>(std::lround(settings.overlayOpacity * 100.0f)));
    mix(static_cast<uint64_t>(settings.colorFovRing));
    mix(static_cast<uint64_t>(settings.colorBoxes));
    mix(static_cast<uint64_t>(settings.colorLockedBox));
    mix(static_cast<uint64_t>(settings.colorTracer));
    mix(static_cast<uint64_t>(settings.colorHeadDot));
    mix(static_cast<uint64_t>(settings.colorContextRing));
    // Custom crosshair: every field it draws from, or its edits go stale.
    mix(settings.crosshair.enabled);
    mix(static_cast<uint64_t>(settings.crosshair.style));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.length * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.gap * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.thickness * 100.0f)));
    mix(settings.crosshair.centerDot);
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.dotSize * 100.0f)));
    mix(static_cast<uint64_t>(settings.crosshair.color));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.opacity * 100.0f)));
    mix(settings.crosshair.outline);
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.outlineThickness * 100.0f)));
    mix(static_cast<uint64_t>(settings.crosshair.outlineColor));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.outlineOpacity * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.circleRadius * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.rotation * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.offsetX * 100.0f)));
    mix(static_cast<uint64_t>(std::lround(settings.crosshair.offsetY * 100.0f)));
    mix(settings.crosshair.independentArms);
    mix(static_cast<uint64_t>(settings.crosshair.topLength));
    mix(static_cast<uint64_t>(settings.crosshair.bottomLength));
    mix(static_cast<uint64_t>(settings.crosshair.leftLength));
    mix(static_cast<uint64_t>(settings.crosshair.rightLength));
    mix(settings.crosshair.separateDotColor);
    mix(static_cast<uint64_t>(settings.crosshair.dotColor));
    mix(static_cast<uint64_t>(captureW));
    mix(static_cast<uint64_t>(captureH));
    return key;
}

void drawOverlay(Frame& frame, const std::vector<Detection>& detections, const OverlayOptions& opts)
{
    if (frame.empty())
        return;

    if (opts.showFovRing && opts.fovPixels > 0)
    {
        if (opts.lockFovPixels > 0)
        {
            // Enhanced path: bright lock circle, plus the dim context
            // boundary only when the user left the visualization on.
            drawCircle(frame,
                       static_cast<int>(opts.centerX),
                       static_cast<int>(opts.centerY),
                       opts.lockFovPixels,
                       opts.fovColor, opts.opacity * 0.95f);
            if (opts.showContextRing)
                drawCircle(frame,
                           static_cast<int>(opts.centerX),
                           static_cast<int>(opts.centerY),
                           opts.fovPixels,
                           opts.contextColor, opts.opacity * 0.45f);
        }
        else
        {
            drawCircle(frame,
                       static_cast<int>(opts.centerX),
                       static_cast<int>(opts.centerY),
                       opts.fovPixels,
                       opts.fovColor, opts.opacity * 0.9f);
        }
    }

    for (size_t i = 0; i < detections.size(); ++i)
    {
        const Detection& d = detections[i];
        const bool isTarget = (static_cast<int>(i) == opts.targetIndex);

        if (opts.showBoxes)
        {
            const uint32_t color = isTarget ? opts.targetColor :
                (d.confirmed ? opts.boxColor : opts.unconfirmedColor);
            drawRect(frame,
                     static_cast<int>(d.x), static_cast<int>(d.y),
                     static_cast<int>(d.x + d.width), static_cast<int>(d.y + d.height),
                     color, opts.opacity, 2);

            if (opts.showHeadDot)
            {
                const int hx = static_cast<int>(d.centerX() + opts.aimOffsetX);
                const int hy = static_cast<int>(d.y + d.height * opts.aimHeightRatio + opts.aimOffsetY);
                drawCircle(frame, hx, hy, 3, opts.headDotColor, opts.opacity);
            }
        }

        if (isTarget && opts.showTracer)
        {
            drawLine(frame,
                     static_cast<int>(opts.centerX), static_cast<int>(opts.centerY),
                     static_cast<int>(d.centerX() + opts.aimOffsetX),
                     static_cast<int>(d.y + d.height * opts.aimHeightRatio + opts.aimOffsetY),
                     opts.tracerColor, opts.opacity, 1);
        }
    }

    // Custom crosshair renders last (topmost). Same shared geometry as the
    // overlay and preview; center is frame center plus the visual-only offset.
    if (opts.showCustomCrosshair)
    {
        CrosshairSettings xhSettings = opts.crosshair;
        sanitizeCrosshair(xhSettings);
        const CrosshairDraw xh = buildCrosshair(
            xhSettings,
            opts.centerX + xhSettings.offsetX,
            opts.centerY + xhSettings.offsetY);
        emitCrosshairFrame(frame, xh.outline, opts.opacity);
        emitCrosshairFrame(frame, xh.main, opts.opacity);
    }
}

// ==================== minimal PNG writer (zlib-free, stored deflate) ====================
// Writes an uncompressed (stored-block) PNG. Small and dependency-free.

namespace
{

void put32(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v >> 24));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v));
}

void putChunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& data)
{
    put32(out, static_cast<uint32_t>(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = start; i < out.size(); ++i)
    {
        crc ^= out[i];
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & ~((crc & 1) - 1));
    }
    put32(out, crc ^ 0xFFFFFFFFu);
}

} // namespace

bool saveFramePng(const Frame& frame, const std::string& path)
{
    if (frame.empty())
        return false;

    std::vector<uint8_t> png;
    const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    png.insert(png.end(), sig, sig + 8);

    // IHDR
    std::vector<uint8_t> ihdr;
    put32(ihdr, static_cast<uint32_t>(frame.width));
    put32(ihdr, static_cast<uint32_t>(frame.height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(2);  // color type RGB
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    putChunk(png, "IHDR", ihdr);

    // IDAT: stored deflate blocks, filter byte 0 per row
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(frame.height) * (1 + frame.width * 3));
    for (int y = 0; y < frame.height; ++y)
    {
        raw.push_back(0); // filter: none
        for (int x = 0; x < frame.width; ++x)
        {
            const uint8_t* px = frame.at(x, y);
            raw.push_back(px[2]); // R
            raw.push_back(px[1]); // G
            raw.push_back(px[0]); // B
        }
    }

    std::vector<uint8_t> idat;
    size_t offset = 0;
    const size_t maxBlock = 65535;
    idat.push_back(0x78); // zlib header (CMF)
    idat.push_back(0x01); // FLG
    while (offset < raw.size())
    {
        const size_t len = std::min(maxBlock, raw.size() - offset);
        const bool last = (offset + len >= raw.size());
        idat.push_back(last ? 0x01 : 0x00); // BFINAL | BTYPE=00 (stored)
        const uint16_t len16 = static_cast<uint16_t>(len);
        idat.push_back(static_cast<uint8_t>(len16));
        idat.push_back(static_cast<uint8_t>(len16 >> 8));
        idat.push_back(static_cast<uint8_t>(~len16));
        idat.push_back(static_cast<uint8_t>(~len16 >> 8));
        idat.insert(idat.end(), raw.begin() + static_cast<long long>(offset),
                    raw.begin() + static_cast<long long>(offset) + len);
        offset += len;
    }
    // adler32
    uint32_t a = 1, b = 0;
    for (uint8_t byte : raw)
    {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    put32(idat, (b << 16) | a);
    putChunk(png, "IDAT", idat);

    putChunk(png, "IEND", {});

    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f)
        return false;
    const size_t written = fwrite(png.data(), 1, png.size(), f);
    fclose(f);
    return written == png.size();
}

} // namespace ua

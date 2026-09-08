#include "capture/game_capture.h"

#include "capture/dxgi_capture.h"
#include "core/logger.h"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace ua
{

namespace
{

BOOL CALLBACK collectMonitor(HMONITOR handle, HDC, LPRECT, LPARAM data)
{
    auto* out = reinterpret_cast<std::vector<MonitorInfo>*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(handle, &info))
        return TRUE;
    MonitorInfo entry;
    entry.rect = info.rcMonitor;
    entry.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    const int w = entry.rect.right - entry.rect.left;
    const int h = entry.rect.bottom - entry.rect.top;
    char name[64]{};
    WideCharToMultiByte(CP_UTF8, 0, info.szDevice, -1, name, static_cast<int>(sizeof(name)),
                        nullptr, nullptr);
    char label[128]{};
    std::snprintf(label, sizeof(label), "%s %dx%d%s", name, w, h,
                  entry.primary ? " (primary)" : "");
    entry.label = label;
    out->push_back(entry);
    return TRUE;
}

} // namespace

std::vector<MonitorInfo> listMonitors()
{
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(nullptr, nullptr, collectMonitor,
                        reinterpret_cast<LPARAM>(&monitors));
    // Stable indices: primary display is always 0.
    std::stable_partition(monitors.begin(), monitors.end(),
                          [](const MonitorInfo& m) { return m.primary; });
    if (monitors.empty())
    {
        MonitorInfo fallback;
        fallback.rect = { 0, 0, GetSystemMetrics(SM_CXSCREEN),
                          GetSystemMetrics(SM_CYSCREEN) };
        fallback.label = "Primary display";
        fallback.primary = true;
        monitors.push_back(fallback);
    }
    return monitors;
}

RECT monitorRect(int index)
{
    const std::vector<MonitorInfo> monitors = listMonitors();
    if (index >= 0 && index < static_cast<int>(monitors.size()))
        return monitors[static_cast<size_t>(index)].rect;
    for (const auto& m : monitors)
        if (m.primary)
            return m.rect;
    return monitors.front().rect;
}

GameCapture::GameCapture(int screenWidth, int screenHeight, int captureWidth, int captureHeight,
                         int monitorIndex)
    : m_screenW(screenWidth > 0 ? screenWidth : GetSystemMetrics(SM_CXSCREEN)),
      m_screenH(screenHeight > 0 ? screenHeight : GetSystemMetrics(SM_CYSCREEN)),
      m_captureW(captureWidth > 0 ? captureWidth : 500),
      m_captureH(captureHeight > 0 ? captureHeight : 500),
      m_monitorIndex(std::max(0, monitorIndex))
{
}

bool GameCapture::initialize()
{
    m_source = std::make_unique<DxgiCapture>(m_captureW, m_captureH, m_monitorIndex);

    // The AI watches the center of the selected monitor. With the control
    // overlay focused, GetForegroundWindow() is this app, not the game, so
    // window tracking was replaced by an explicit monitor choice.
    if (!m_source->initialize(nullptr))
    {
        Logger::warn("GameCapture initialize failed - will keep retrying");
        return false;
    }
    return true;
}

bool GameCapture::isReady() const
{
    return m_source && m_source->isReady();
}

RECT GameCapture::region() const
{
    const auto* dxgi = dynamic_cast<const DxgiCapture*>(m_source.get());
    return dxgi ? dxgi->region() : RECT{};
}

Frame GameCapture::get_frame()
{
    Frame grabbed;
    if (m_source && m_source->grab(grabbed))
        return grabbed;
    return Frame{};
}

bool GameCapture::resizeRegion(int width, int height)
{
    if (!m_source || !m_source->resizeRegion(width, height))
        return false;
    m_captureW = width;
    m_captureH = height;
    return true;
}

} // namespace ua

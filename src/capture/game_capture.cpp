#include "capture/game_capture.h"

#include "capture/dxgi_capture.h"
#include "core/logger.h"

#include <memory>

namespace ua
{

GameCapture::GameCapture(int screenWidth, int screenHeight, int captureWidth, int captureHeight,
                         const std::string& targetWindow)
    : m_screenW(screenWidth > 0 ? screenWidth : GetSystemMetrics(SM_CXSCREEN)),
      m_screenH(screenHeight > 0 ? screenHeight : GetSystemMetrics(SM_CYSCREEN)),
      m_captureW(captureWidth > 0 ? captureWidth : 500),
      m_captureH(captureHeight > 0 ? captureHeight : 500),
      m_targetWindow(targetWindow)
{
}

HWND GameCapture::findGameWindow() const
{
    if (!m_targetWindow.empty())
    {
        HWND hwnd = FindWindowA(nullptr, m_targetWindow.c_str());
        if (hwnd)
            return hwnd;
    }

    return nullptr;
}

bool GameCapture::initialize()
{
    m_source = std::make_unique<DxgiCapture>(m_captureW, m_captureH);

    // With the control overlay focused, GetForegroundWindow() is this app,
    // not the game. Capturing around it made the model see the UI and could
    // produce arbitrary pointer moves. An explicit target is honored;
    // otherwise DXGI captures the center of the primary display.
    HWND window = nullptr;
    if (!m_targetWindow.empty())
        window = FindWindowA(nullptr, m_targetWindow.c_str());

    if (!m_source->initialize(window))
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

#include "capture/dxgi_capture.h"

#include "capture/game_capture.h"
#include "core/logger.h"

#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_2.h>
#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>

namespace ua
{

namespace
{

HRESULT hrFromLastError()
{
    return HRESULT_FROM_WIN32(GetLastError());
}

} // namespace

DxgiCapture::DxgiCapture(int regionWidth, int regionHeight, int monitorIndex)
    : m_regionW(regionWidth > 0 ? regionWidth : 500),
      m_regionH(regionHeight > 0 ? regionHeight : 500),
      m_monitorIndex(std::max(0, monitorIndex))
{
}

DxgiCapture::~DxgiCapture()
{
    releaseDuplication();
    if (m_staging) m_staging->Release();
    if (m_context) m_context->Release();
    if (m_device) m_device->Release();
}

bool DxgiCapture::createDevice()
{
    D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL created{};

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        featureLevels,
        static_cast<UINT>(std::size(featureLevels)),
        D3D11_SDK_VERSION,
        &m_device,
        &created,
        &m_context);

    if (FAILED(hr))
    {
        Logger::error("D3D11CreateDevice failed: 0x" + std::to_string(static_cast<unsigned>(hr)));
        return false;
    }
    return true;
}

bool DxgiCapture::findOutput()
{
    IDXGIDevice* dxgiDevice = nullptr;
    HRESULT hr = m_device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice));
    if (FAILED(hr)) return false;

    IDXGIAdapter* adapter = nullptr;
    hr = dxgiDevice->GetAdapter(&adapter);
    dxgiDevice->Release();
    if (FAILED(hr)) return false;

    // Duplicate the selected monitor's output (index 0 = primary).
    // Falls back to output 0 when the index is out of range.
    IDXGIOutput* output = nullptr;
    hr = adapter->EnumOutputs(static_cast<UINT>(m_monitorIndex), &output);
    if (FAILED(hr))
        hr = adapter->EnumOutputs(0, &output);
    adapter->Release();
    if (FAILED(hr)) return false;

    // DuplicateOutput lives on IDXGIOutput1 (Desktop Duplication API).
    IDXGIOutput1* output1 = nullptr;
    hr = output->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void**>(&output1));
    output->Release();
    if (FAILED(hr)) return false;

    hr = output1->DuplicateOutput(m_device, &m_duplication);
    output1->Release();
    return SUCCEEDED(hr);
}

bool DxgiCapture::initialize(HWND targetWindow)
{
    if (m_ready)
        return true;

    if (!createDevice())
        return false;

    // Determine the region: center of the selected monitor, or center of
    // the target window's client rect when one is passed explicitly.
    RECT regionSource = monitorRect(m_monitorIndex);

    if (targetWindow && IsWindow(targetWindow))
    {
        RECT client{};
        GetClientRect(targetWindow, &client);
        POINT origin{ 0, 0 };
        ClientToScreen(targetWindow, &origin);
        regionSource.left = origin.x;
        regionSource.top = origin.y;
        regionSource.right = origin.x + client.right;
        regionSource.bottom = origin.y + client.bottom;
    }

    const int cx = (regionSource.left + regionSource.right) / 2;
    const int cy = (regionSource.top + regionSource.bottom) / 2;

    m_region.left = cx - m_regionW / 2;
    m_region.top = cy - m_regionH / 2;
    m_region.right = m_region.left + m_regionW;
    m_region.bottom = m_region.top + m_regionH;

    // Clamp to the selected monitor's bounds (negative offsets happen with
    // left/above secondary displays, so clamp against the monitor rect, not
    // against a zero origin).
    const RECT bounds = monitorRect(m_monitorIndex);
    const int boundW = bounds.right - bounds.left;
    const int boundH = bounds.bottom - bounds.top;
    if (m_regionW > boundW) m_regionW = boundW;
    if (m_regionH > boundH) m_regionH = boundH;
    if (m_region.left < bounds.left)
    {
        m_region.right += bounds.left - m_region.left;
        m_region.left = bounds.left;
    }
    if (m_region.top < bounds.top)
    {
        m_region.bottom += bounds.top - m_region.top;
        m_region.top = bounds.top;
    }
    if (m_region.right > bounds.right)
    {
        m_region.left -= m_region.right - bounds.right;
        m_region.right = bounds.right;
    }
    if (m_region.bottom > bounds.bottom)
    {
        m_region.top -= m_region.bottom - bounds.bottom;
        m_region.bottom = bounds.bottom;
    }
    m_regionW = m_region.right - m_region.left;
    m_regionH = m_region.bottom - m_region.top;

    if (!findOutput())
    {
        Logger::warn("IDXGIOutput::DuplicateOutput failed - is a game/exclusive fullscreen running?");
        return false;
    }

    // Staging texture matching the region size.
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(m_regionW);
    desc.Height = static_cast<UINT>(m_regionH);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, &m_staging);
    if (FAILED(hr))
    {
        Logger::error("CreateTexture2D (staging) failed: 0x" + std::to_string(static_cast<unsigned>(hr)));
        return false;
    }

    m_ready = true;
    Logger::info("DxgiCapture ready: region " + std::to_string(m_regionW) + "x" + std::to_string(m_regionH) +
                 " at (" + std::to_string(m_region.left) + "," + std::to_string(m_region.top) + ")");
    return true;
}

void DxgiCapture::releaseDuplication()
{
    if (m_duplication)
    {
        m_duplication->ReleaseFrame();
        m_duplication->Release();
        m_duplication = nullptr;
    }
}

bool DxgiCapture::grab(Frame& out)
{
    if (!m_ready)
        return false;

    DXGI_OUTDUPL_FRAME_INFO frameInfo{};
    IDXGIResource* desktopResource = nullptr;

    const HRESULT acquireHr = m_duplication->AcquireNextFrame(5, &frameInfo, &desktopResource);
    if (acquireHr == DXGI_ERROR_WAIT_TIMEOUT)
        return false; // no new frame yet - caller keeps previous frame
    if (FAILED(acquireHr))
    {
        // Desktop duplication was lost (resolution change, fullscreen switch).
        // Re-acquire it.
        releaseDuplication();
        findOutput();
        return false;
    }

    if (frameInfo.LastPresentTime.QuadPart == 0)
    {
        desktopResource->Release();
        m_duplication->ReleaseFrame();
        return false;
    }

    ID3D11Texture2D* desktopTexture = nullptr;
    HRESULT hr = desktopResource->QueryInterface(__uuidof(ID3D11Texture2D),
                                                 reinterpret_cast<void**>(&desktopTexture));
    desktopResource->Release();
    if (FAILED(hr))
    {
        m_duplication->ReleaseFrame();
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desktopTexture->GetDesc(&desc);

    // Copy the region from the desktop texture into the staging texture.
    const UINT srcLeft = static_cast<UINT>(m_region.left);
    const UINT srcTop = static_cast<UINT>(m_region.top);
    if (srcLeft + m_regionW > static_cast<int>(desc.Width) || srcTop + m_regionH > static_cast<int>(desc.Height))
    {
        desktopTexture->Release();
        m_duplication->ReleaseFrame();
        return false;
    }

    D3D11_BOX box{};
    box.left = srcLeft;
    box.top = srcTop;
    box.right = srcLeft + static_cast<UINT>(m_regionW);
    box.bottom = srcTop + static_cast<UINT>(m_regionH);
    box.front = 0;
    box.back = 1;

    m_context->CopySubresourceRegion(m_staging, 0, 0, 0, 0, desktopTexture, 0, &box);
    desktopTexture->Release();
    m_duplication->ReleaseFrame();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = m_context->Map(m_staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
        return false;

    out.width = m_regionW;
    out.height = m_regionH;
    out.data.resize(static_cast<size_t>(m_regionW) * static_cast<size_t>(m_regionH) * 4);
    out.sequence++;

    const uint8_t* srcRow = static_cast<const uint8_t*>(mapped.pData);
    uint8_t* dstRow = out.data.data();
    for (int y = 0; y < m_regionH; ++y)
    {
        std::memcpy(dstRow, srcRow, out.pitchBytes());
        srcRow += mapped.RowPitch;
        dstRow += out.pitchBytes();
    }

    m_context->Unmap(m_staging, 0);
    return true;
}

bool DxgiCapture::resizeRegion(int width, int height)
{
    if (!m_ready || width <= 0 || height <= 0)
        return false;
    if (width == m_regionW && height == m_regionH)
        return true;

    // Resize around the current center, clamped to the selected monitor.
    const RECT bounds = monitorRect(m_monitorIndex);
    const int boundW = bounds.right - bounds.left;
    const int boundH = bounds.bottom - bounds.top;
    width = std::clamp(width, 1, boundW);
    height = std::clamp(height, 1, boundH);

    const int cx = (m_region.left + m_region.right) / 2;
    const int cy = (m_region.top + m_region.bottom) / 2;
    RECT next{};
    next.left = std::clamp(cx - width / 2, static_cast<int>(bounds.left),
                           static_cast<int>(bounds.right) - width);
    next.top = std::clamp(cy - height / 2, static_cast<int>(bounds.top),
                          static_cast<int>(bounds.bottom) - height);
    next.right = next.left + width;
    next.bottom = next.top + height;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    ID3D11Texture2D* replacement = nullptr;
    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &replacement)))
        return false;

    if (m_staging) m_staging->Release();
    m_staging = replacement;
    m_region = next;
    m_regionW = width;
    m_regionH = height;
    return true;
}

} // namespace ua

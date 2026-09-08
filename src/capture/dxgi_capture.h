#pragma once

#include "capture/icapture.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>

#include <string>

namespace ua
{

// Captures a centered region of the desktop using DXGI Desktop Duplication.
// Fast and reliable; no game hooking required.
class DxgiCapture : public ICaptureSource
{
public:
    DxgiCapture(int regionWidth, int regionHeight, int monitorIndex = 0);
    ~DxgiCapture() override;

    bool initialize(HWND targetWindow = nullptr);
    bool grab(Frame& out) override;
    bool resizeRegion(int width, int height) override;
    bool isReady() const override { return m_ready; }
    int width() const override { return m_regionW; }
    int height() const override { return m_regionH; }

    // Returns the capture region in desktop coordinates (used to translate
    // detections back to screen space for aim input).
    RECT region() const { return m_region; }

private:
    bool createDevice();
    bool findOutput();
    void releaseDuplication();

    int m_regionW;
    int m_regionH;
    int m_monitorIndex;
    RECT m_region{};
    bool m_ready = false;

    ID3D11Device* m_device = nullptr;
    ID3D11DeviceContext* m_context = nullptr;
    IDXGIOutputDuplication* m_duplication = nullptr;
    ID3D11Texture2D* m_staging = nullptr;

    std::string m_lastError;
};

} // namespace ua

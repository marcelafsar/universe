#include "gui/app.h"

#include "gui/ui.h"
#include "gui/ui_icons.h"
#include "aim/aim_point.h"
#include "input/input_factory.h"
#include "input/interception_manager.h"
#include "core/logger.h"
#include "vision/overlay.h"
#include "vision/low_fov.h"
#include "vision/crosshair.h"
#include "capture/game_capture.h"
#include "auth/keyauth_client.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <commdlg.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <thread>
#include <vector>
#include <windowsx.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace ua
{

namespace
{

void putLayerPixel(std::vector<uint32_t>& pixels, int width, int height,
                   int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha)
{
    if (x < 0 || y < 0 || x >= width || y >= height || alpha == 0)
        return;
    uint32_t& dst = pixels[static_cast<size_t>(y) * width + x];
    const uint8_t oldAlpha = static_cast<uint8_t>(dst >> 24);
    if (alpha < oldAlpha)
        return;
    const uint32_t pr = static_cast<uint32_t>(r) * alpha / 255;
    const uint32_t pg = static_cast<uint32_t>(g) * alpha / 255;
    const uint32_t pb = static_cast<uint32_t>(b) * alpha / 255;
    dst = (static_cast<uint32_t>(alpha) << 24) | (pr << 16) | (pg << 8) | pb;
}

void drawLayerLine(std::vector<uint32_t>& pixels, int width, int height,
                   int x1, int y1, int x2, int y2,
                   uint8_t r, uint8_t g, uint8_t b, uint8_t alpha, int thickness = 1)
{
    const int dx = std::abs(x2 - x1);
    const int dy = std::abs(y2 - y1);
    const int sx = x1 < x2 ? 1 : -1;
    const int sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;
    int x = x1;
    int y = y1;
    while (true)
    {
        for (int oy = -thickness / 2; oy <= thickness / 2; ++oy)
            for (int ox = -thickness / 2; ox <= thickness / 2; ++ox)
                putLayerPixel(pixels, width, height, x + ox, y + oy, r, g, b, alpha);
        if (x == x2 && y == y2) break;
        const int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}

void drawLayerRect(std::vector<uint32_t>& pixels, int width, int height,
                   int left, int top, int right, int bottom,
                   uint8_t r, uint8_t g, uint8_t b, uint8_t alpha, int thickness)
{
    drawLayerLine(pixels, width, height, left, top, right, top, r, g, b, alpha, thickness);
    drawLayerLine(pixels, width, height, right, top, right, bottom, r, g, b, alpha, thickness);
    drawLayerLine(pixels, width, height, right, bottom, left, bottom, r, g, b, alpha, thickness);
    drawLayerLine(pixels, width, height, left, bottom, left, top, r, g, b, alpha, thickness);
}

inline void argbToRgb(uint32_t argb, uint8_t& r, uint8_t& g, uint8_t& b)
{
    r = static_cast<uint8_t>(argb >> 16);
    g = static_cast<uint8_t>(argb >> 8);
    b = static_cast<uint8_t>(argb);
}

// Crosshair rasterizers for the layered overlay. Outline geometry is drawn
// first, then main geometry over it, from one shared CrosshairDraw.
void stampLayerSegment(std::vector<uint32_t>& pixels, int width, int height,
                       const XHLine& line)
{
    const float half = line.width * 0.5f;
    const float minX = std::min(line.x1, line.x2) - half - 1.0f;
    const float maxX = std::max(line.x1, line.x2) + half + 1.0f;
    const float minY = std::min(line.y1, line.y2) - half - 1.0f;
    const float maxY = std::max(line.y1, line.y2) + half + 1.0f;
    const float dx = line.x2 - line.x1;
    const float dy = line.y2 - line.y1;
    const float len2 = dx * dx + dy * dy;
    uint8_t r, g, b;
    argbToRgb(line.color, r, g, b);
    const uint8_t a = static_cast<uint8_t>(std::clamp(line.opacity, 0.0f, 1.0f) * 255.0f);
    for (int y = static_cast<int>(std::floor(minY)); y <= static_cast<int>(std::ceil(maxY)); ++y)
    {
        for (int x = static_cast<int>(std::floor(minX)); x <= static_cast<int>(std::ceil(maxX)); ++x)
        {
            float t = len2 > 0.0f ? ((x + 0.5f - line.x1) * dx + (y + 0.5f - line.y1) * dy) / len2 : 0.0f;
            t = std::clamp(t, 0.0f, 1.0f);
            const float px = line.x1 + dx * t - (x + 0.5f);
            const float py = line.y1 + dy * t - (y + 0.5f);
            if (px * px + py * py <= half * half)
                putLayerPixel(pixels, width, height, x, y, r, g, b, a);
        }
    }
}

void stampLayerRing(std::vector<uint32_t>& pixels, int width, int height,
                    const XHRing& ring)
{
    const float half = ring.width * 0.5f;
    const float outer = ring.radius + half + 1.0f;
    uint8_t r, g, b;
    argbToRgb(ring.color, r, g, b);
    const uint8_t a = static_cast<uint8_t>(std::clamp(ring.opacity, 0.0f, 1.0f) * 255.0f);
    for (int y = static_cast<int>(std::floor(ring.cy - outer));
         y <= static_cast<int>(std::ceil(ring.cy + outer)); ++y)
    {
        for (int x = static_cast<int>(std::floor(ring.cx - outer));
             x <= static_cast<int>(std::ceil(ring.cx + outer)); ++x)
        {
            const float dx = (x + 0.5f) - ring.cx;
            const float dy = (y + 0.5f) - ring.cy;
            if (std::abs(std::sqrt(dx * dx + dy * dy) - ring.radius) <= half)
                putLayerPixel(pixels, width, height, x, y, r, g, b, a);
        }
    }
}

void stampLayerDisc(std::vector<uint32_t>& pixels, int width, int height,
                    const XHDot& dot)
{
    const float outer = dot.radius + 1.0f;
    uint8_t r, g, b;
    argbToRgb(dot.color, r, g, b);
    const uint8_t a = static_cast<uint8_t>(std::clamp(dot.opacity, 0.0f, 1.0f) * 255.0f);
    for (int y = static_cast<int>(std::floor(dot.cy - outer));
         y <= static_cast<int>(std::ceil(dot.cy + outer)); ++y)
    {
        for (int x = static_cast<int>(std::floor(dot.cx - outer));
             x <= static_cast<int>(std::ceil(dot.cx + outer)); ++x)
        {
            const float dx = (x + 0.5f) - dot.cx;
            const float dy = (y + 0.5f) - dot.cy;
            if (dx * dx + dy * dy <= dot.radius * dot.radius)
                putLayerPixel(pixels, width, height, x, y, r, g, b, a);
        }
    }
}

void emitCrosshairLayer(std::vector<uint32_t>& pixels, int width, int height,
                        const CrosshairGeometry& geo)
{
    for (const XHLine& line : geo.lines)
        stampLayerSegment(pixels, width, height, line);
    for (const XHRing& ring : geo.rings)
        stampLayerRing(pixels, width, height, ring);
    for (const XHDot& dot : geo.dots)
        stampLayerDisc(pixels, width, height, dot);
}

void drawFrameLabel(Frame& frame, const std::string& text)
{
    if (frame.empty() || text.empty())
        return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = frame.width;
    bmi.bmiHeader.biHeight = -frame.height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC dc = CreateCompatibleDC(nullptr);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bitmap || !bits)
    {
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        return;
    }
    std::memcpy(bits, frame.data.data(), frame.data.size());
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    HFONT font = CreateFontA(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE extent{};
    GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &extent);
    RECT background{ 6, 6, 14 + extent.cx, 13 + extent.cy };
    HBRUSH brush = CreateSolidBrush(RGB(18, 20, 26));
    FillRect(dc, &background, brush);
    DeleteObject(brush);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutA(dc, 10, 9, text.c_str(), static_cast<int>(text.size()));
    std::memcpy(frame.data.data(), bits, frame.data.size());
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(font);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

} // namespace

App::~App()
{
    std::lock_guard<std::mutex> lock(m_pipelineMutex);
    if (pipeline)
        pipeline->stop();

    cleanupFovOverlay();
    cleanupDebugResources();
    cleanupDeviceResources();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (m_wc.hInstance)
        UnregisterClassW(m_wc.lpszClassName, m_wc.hInstance);
    if (m_debugWc.hInstance)
        UnregisterClassW(m_debugWc.lpszClassName, m_debugWc.hInstance);
    if (m_fovWc.hInstance)
        UnregisterClassW(m_fovWc.lpszClassName, m_fovWc.hInstance);
    if (m_iconLarge) DestroyIcon(m_iconLarge);
    if (m_iconSmall) DestroyIcon(m_iconSmall);
}

LRESULT CALLBACK App::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    // Handle title-area dragging before forwarding events to ImGui. This
    // keeps the drag mouse sequence out of ImGui entirely, preventing a stale
    // held-button state after the window is moved.
    if (app)
    {
        if (msg == WM_LBUTTONDOWN)
        {
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            RECT client{};
            GetClientRect(hwnd, &client);
            if (x >= 0 && x < client.right - 78 && y >= 0 && y < 44)
            {
                POINT cursor{};
                RECT rect{};
                GetCursorPos(&cursor);
                GetWindowRect(hwnd, &rect);
                app->m_dragOffsetX = cursor.x - rect.left;
                app->m_dragOffsetY = cursor.y - rect.top;
                app->m_nativeMove = true;
                SetCapture(hwnd);
                return 0;
            }
        }
        else if (msg == WM_MOUSEMOVE && app->m_nativeMove)
        {
            POINT cursor{};
            GetCursorPos(&cursor);
            app->m_panelAnchorX = cursor.x - app->m_dragOffsetX;
            app->m_panelAnchorY = cursor.y - app->m_dragOffsetY;
            SetWindowPos(hwnd, nullptr, app->m_panelAnchorX, app->m_panelAnchorY,
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        else if (msg == WM_LBUTTONUP && app->m_nativeMove)
        {
            ReleaseCapture();
            app->m_nativeMove = false;
            return 0;
        }
        else if (msg == WM_CAPTURECHANGED && app->m_nativeMove)
        {
            app->m_nativeMove = false;
        }
    }

    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED)
            {
                App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
                if (app)
                    app->m_swapChainDirty = true;
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_CLOSE:
        {
            App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (app)
                app->setPanelVisible(false);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool App::createWindow()
{
    m_wc.cbSize = sizeof(WNDCLASSEXW);
    m_wc.style = CS_HREDRAW | CS_VREDRAW;
    m_wc.lpfnWndProc = wndProc;
    m_wc.hInstance = GetModuleHandleW(nullptr);
    m_wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    m_wc.hbrBackground = nullptr;
    m_wc.lpszClassName = L"UniverseAiWindow";
    // The Universe mark is rasterised from the same vector definition the UI
    // draws, so the shell icon and the in-app logo never drift apart.
    m_iconLarge = ui::icon::createAppIcon(32);
    m_iconSmall = ui::icon::createAppIcon(16);
    m_wc.hIcon = m_iconLarge;
    m_wc.hIconSm = m_iconSmall;
    if (!RegisterClassExW(&m_wc))
        return false;

    const int w = 330; // loader footprint; ui::desiredWindowSize() grows it
    const int h = 290;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    m_panelAnchorX = work.right - w - 24;
    m_panelAnchorY = work.top + (work.bottom - work.top - h) / 2;

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
        m_wc.lpszClassName,
        L"Universe AI",
        WS_POPUP,
        m_panelAnchorX, m_panelAnchorY, w, h,
        nullptr, nullptr, m_wc.hInstance, nullptr);
    if (!m_hwnd)
        return false;

    m_windowWidth = w;
    m_windowHeight = h;
    SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (m_iconLarge) SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(m_iconLarge));
    if (m_iconSmall) SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_iconSmall));
    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    SetWindowDisplayAffinity(m_hwnd, settings.streamProof ? 0x00000011 : WDA_NONE);

    // Ask Windows 11 for native rounded popup corners. Older versions simply
    // ignore this attribute.
    const DWORD cornerAttribute = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
    const int roundPreference = 2;    // DWMWCP_ROUND
    DwmSetWindowAttribute(m_hwnd, cornerAttribute, &roundPreference, sizeof(roundPreference));
    return true;
}

bool App::createDeviceResources()
{
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    sd.BufferCount = 2;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
        D3D11_SDK_VERSION, &sd, &m_swapChain, &m_device, &m_featureLevel, &m_context);
    if (FAILED(hr))
    {
        Logger::error("D3D11CreateDeviceAndSwapChain failed: 0x" + std::to_string(static_cast<unsigned>(hr)));
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ui::loadFonts(exeDir.string());
    ImGui::StyleColorsDark();
    ui::applyStyle(settings.uiTheme);

    if (!ImGui_ImplWin32_Init(m_hwnd))
        return false;
    if (!ImGui_ImplDX11_Init(m_device, m_context))
        return false;

    // Auxiliary vision windows are intentionally not created here. Some DXGI
    // drivers surface an output window while CreateSwapChain is running even
    // when its HWND was created hidden. Creating both windows only after
    // authentication makes a pre-auth debug-window flash impossible.
    return true;
}

LRESULT CALLBACK App::debugWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE)
    {
        const auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    switch (msg)
    {
        case WM_CLOSE:
            if (app) app->setDebugVisible(false);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

LRESULT CALLBACK App::fovWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_ERASEBKGND: return 1;
        default: return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

bool App::createDebugWindow()
{
    m_debugWc.cbSize = sizeof(WNDCLASSEXW);
    m_debugWc.style = CS_HREDRAW | CS_VREDRAW;
    m_debugWc.lpfnWndProc = debugWndProc;
    m_debugWc.hInstance = m_wc.hInstance;
    m_debugWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    m_debugWc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    m_debugWc.lpszClassName = L"UniverseAiDebugWindow";
    m_debugWc.hIcon = m_iconLarge;
    m_debugWc.hIconSm = m_iconSmall;
    if (!RegisterClassExW(&m_debugWc))
        return false;

    const int side = std::clamp(settings.fovSize, 10, 600);
    RECT rect{ 0, 0, side, side };
    AdjustWindowRectEx(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE,
                       WS_EX_TOOLWINDOW | WS_EX_TOPMOST);
    m_debugHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        m_debugWc.lpszClassName,
        L"Universe AI - FOV Debug",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, m_debugWc.hInstance, this);
    if (!m_debugHwnd)
        return false;
    // Authentication is the visibility boundary. A persisted debug=true
    // setting must never make this native window appear during startup.
    ShowWindow(m_debugHwnd, SW_HIDE);
    SetWindowPos(m_debugHwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowDisplayAffinity(m_debugHwnd, settings.streamProof ? 0x00000011 : WDA_NONE);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferDesc.Width = static_cast<UINT>(side);
    sd.BufferDesc.Height = static_cast<UINT>(side);
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferCount = 2;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_debugHwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory* factory = nullptr;
    HRESULT hr = m_device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice));
    if (SUCCEEDED(hr)) hr = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(hr)) hr = factory->CreateSwapChain(m_device, &sd, &m_debugSwapChain);
    if (factory) factory->Release();
    if (adapter) adapter->Release();
    if (dxgiDevice) dxgiDevice->Release();
    if (FAILED(hr))
        return false;

    m_debugSide = side;
    return true;
}

bool App::createFovOverlay()
{
    m_fovWc.cbSize = sizeof(WNDCLASSEXW);
    m_fovWc.style = CS_HREDRAW | CS_VREDRAW;
    m_fovWc.lpfnWndProc = fovWndProc;
    m_fovWc.hInstance = m_wc.hInstance;
    m_fovWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    m_fovWc.hbrBackground = nullptr;
    m_fovWc.lpszClassName = L"UniverseAiFovOverlay";
    if (!RegisterClassExW(&m_fovWc))
        return false;

    m_fovHwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        m_fovWc.lpszClassName, L"Universe AI - Visual Overlay", WS_POPUP,
        0, 0, settings.fovSize + 16, settings.fovSize + 16,
        nullptr, nullptr, m_fovWc.hInstance, this);
    if (!m_fovHwnd)
        return false;
    ShowWindow(m_fovHwnd, SW_HIDE);
    SetWindowDisplayAffinity(m_fovHwnd, settings.streamProof ? 0x00000011 : WDA_NONE);
    return true;
}

void App::resizeDebugWindow(int side)
{
    if (!m_debugHwnd || !m_debugSwapChain || side == m_debugSide)
        return;
    // Wide clamp: follows the adaptive context tier (300/600/800+), which the
    // render loop passes as the live frame width. Never the lock size here.
    side = std::clamp(side, 10, 4096);
    m_debugSwapChain->ResizeBuffers(0, static_cast<UINT>(side), static_cast<UINT>(side), DXGI_FORMAT_UNKNOWN, 0);
    RECT rect{ 0, 0, side, side };
    AdjustWindowRectEx(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_TOOLWINDOW);
    SetWindowPos(m_debugHwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    m_debugSide = side;
}

void App::setDebugVisible(bool visible)
{
    // Keep the user's preference, but never honor it until KeyAuth has
    // succeeded and the authenticated vision pipeline is actually running.
    settings.showScreenCapture = visible;
    if (!m_debugHwnd)
        return;
    const bool authenticated = auth && auth->authenticated();
    const bool pipelineReady = pipeline && pipeline->running();
    if (visible && authenticated && pipelineReady)
    {
        resizeDebugWindow(settings.fovSize);
        ShowWindow(m_debugHwnd, SW_SHOW);
        SetWindowPos(m_debugHwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    else
    {
        ShowWindow(m_debugHwnd, SW_HIDE);
    }
}

void App::setStreamProof(bool enabled)
{
    settings.streamProof = enabled;
    const DWORD affinity = enabled ? 0x00000011 : WDA_NONE;
    if (m_hwnd) SetWindowDisplayAffinity(m_hwnd, affinity);
    if (m_debugHwnd) SetWindowDisplayAffinity(m_debugHwnd, affinity);
    if (m_fovHwnd) SetWindowDisplayAffinity(m_fovHwnd, affinity);
}

void App::updateFovSize(int side)
{
    side = std::clamp(side, 10, 600);
    settings.fovSize = side;
    settings.captureWidth = side;
    settings.captureHeight = side;
    if (settings.debugDetectionLogging)
    {
        Logger::debug("[fov] UI=" + std::to_string(side) +
                      " runtime=" + std::to_string(settings.fovSize) +
                      " lockRadius=" + std::to_string(lowfov::radiusFor(side)) +
                      " context=" + (settings.enhancedLowFov
                                       ? std::to_string(lowfov::enhancedContextFov(side))
                                       : std::to_string(side)) +
                      " enhanced=" + (settings.enhancedLowFov ? "on" : "off") +
                      " showCtx=" + (settings.showContextWindowFov ? "on" : "off"));
    }
    if (pipeline)
        pipeline->requestCaptureSize(side);
    resizeDebugWindow(side);
    m_lastDebugFrameSequence = 0;
    m_lastDebugDetectionSequence = 0;
    m_lastDebugVisualKey = 0;
    m_lastFovSequence = ~uint64_t{ 0 };
    m_lastFovVisualKey = 0; // force the overlay to rebuild on the new size
}

void App::renderDebugWindow()
{
    if (!settings.showScreenCapture || !m_debugSwapChain || !pipeline)
        return;

    const uint64_t currentFrameSequence = pipeline->frameSequence();
    const uint64_t currentDetectionSequence = pipeline->detectionSequence();
    // Visual settings bypass the frame/detection change check (same lesson as
    // the FOV overlay: a static scene must still repaint on a settings edit).
    const uint64_t debugVisualKey = overlayVisualKey(settings, m_previewW, m_previewH);
    if (currentFrameSequence == 0 ||
        (currentFrameSequence == m_lastDebugFrameSequence &&
         currentDetectionSequence == m_lastDebugDetectionSequence &&
         debugVisualKey == m_lastDebugVisualKey))
        return;

    Frame frame;
    if (!pipeline->latestFrame(frame) || frame.empty())
        return;

    std::vector<Detection> detections;
    uint64_t detectionSeq = 0;
    pipeline->latestDetections(detections, detectionSeq);
    if (settings.showDebugOverlay)
    {
        OverlayOptions opts;
        opts.showBoxes = settings.showTargetBoxes;
        opts.showTracer = settings.showTracerLines;
        opts.showFovRing = settings.showFovRing;
        opts.showHeadDot = settings.showHeadDot;
        opts.opacity = settings.overlayOpacity;
        opts.boxColor = settings.colorBoxes;
        opts.targetColor = settings.colorLockedBox;
        opts.tracerColor = settings.colorTracer;
        opts.fovColor = settings.colorFovRing;
        opts.headDotColor = settings.colorHeadDot;
        opts.contextColor = settings.colorContextRing;
        opts.fovPixels = std::max(1, std::min(frame.width, frame.height) / 2 - 2);
        if (settings.enhancedLowFov)
            opts.lockFovPixels = static_cast<int>(std::lround(
                lowfov::radiusFor(std::clamp(settings.fovSize, 10, 600))));
        else
            opts.lockFovPixels = 0;
        opts.showContextRing = settings.enhancedLowFov && settings.showContextWindowFov;
        opts.showCustomCrosshair = settings.crosshair.enabled;
        opts.crosshair = settings.crosshair;
        opts.targetIndex = pipeline->lockedTarget();
        opts.centerX = frame.width * 0.5f;
        opts.centerY = frame.height * 0.5f;
        opts.aimHeightRatio = aimZoneHeightRatio(settings.aimZone);
        opts.aimOffsetX = settings.aimOffsetX;
        opts.aimOffsetY = settings.aimOffsetY;
        drawOverlay(frame, detections, opts);
    }

    char fpsLabel[160]{};
    if (settings.enhancedLowFov)
        std::snprintf(fpsLabel, sizeof(fpsLabel), "S %.0f | AI %.0f | MAX %.0f | CTX %d LOCK %d TRK %d/%d",
                      pipeline->captureFps(), pipeline->inferenceFps(),
                      pipeline->processingCapacityFps(), pipeline->contextPx(),
                      pipeline->lockFovPx(), pipeline->confirmedTrackCount(),
                      pipeline->trackCount());
    else
        std::snprintf(fpsLabel, sizeof(fpsLabel), "S %.0f | AI %.0f | MAX %.0f",
                      pipeline->captureFps(), pipeline->inferenceFps(),
                      pipeline->processingCapacityFps());
    drawFrameLabel(frame, fpsLabel);

    resizeDebugWindow(frame.width);
    updatePreviewTexture(frame, (frame.sequence << 20) ^ detectionSeq);
    if (!m_previewTex)
        return;
    m_lastDebugFrameSequence = currentFrameSequence;
    m_lastDebugDetectionSequence = currentDetectionSequence;
    m_lastDebugVisualKey = debugVisualKey;

    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(m_debugSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                               reinterpret_cast<void**>(&backBuffer))))
    {
        m_context->CopyResource(backBuffer, m_previewTex);
        backBuffer->Release();
        m_debugSwapChain->Present(settings.vsync ? 1 : 0, 0);
    }
}

void App::cleanupDebugResources()
{
    if (m_debugSwapChain) { m_debugSwapChain->Release(); m_debugSwapChain = nullptr; }
    if (m_debugHwnd) { DestroyWindow(m_debugHwnd); m_debugHwnd = nullptr; }
}

void App::cleanupFovOverlay()
{
    if (m_fovHwnd) { DestroyWindow(m_fovHwnd); m_fovHwnd = nullptr; }
}

void App::renderFovOverlay()
{
    if (!m_fovHwnd || !pipeline)
        return;

    const bool anyVisual = settings.showFovRing ||
                           settings.showTargetBoxes || settings.showTracerLines ||
                           settings.crosshair.enabled;
    if (!anyVisual || !pipeline->captureReady())
    {
        if (IsWindowVisible(m_fovHwnd)) ShowWindow(m_fovHwnd, SW_HIDE);
        m_lastFovDetectionCount = -1;
        return;
    }

    RECT region = pipeline->captureRegion();
    int captureW = region.right - region.left;
    int captureH = region.bottom - region.top;
    if (captureW <= 0 || captureH <= 0)
    {
        // Capture not ready yet (first frames): fall back to the configured
        // lock FOV centered on the SELECTED monitor, never a zero rect.
        captureW = captureH = std::clamp(settings.fovSize, 10, 600);
        const RECT monitor = monitorRect(settings.monitorIndex);
        const int cx = (monitor.left + monitor.right) / 2;
        const int cy = (monitor.top + monitor.bottom) / 2;
        region = { cx - captureW / 2, cy - captureH / 2, cx + captureW / 2, cy + captureH / 2 };
    }

    const uint64_t sequence = pipeline->detectionSequence();
    const int detectionCount = pipeline->detectionCount();
    // One shared key covers every visual input (lock FOV, toggles, paint).
    // Missing entries here used to leave the overlay frozen until an
    // unrelated toggle forced a redraw.
    const uint64_t visualKey = overlayVisualKey(settings, captureW, captureH);
    const bool regionChanged = region.left != m_lastFovRegion.left || region.top != m_lastFovRegion.top ||
                               region.right != m_lastFovRegion.right || region.bottom != m_lastFovRegion.bottom;
    const bool visualChanged = visualKey != m_lastFovVisualKey;
    const bool detectionsChanged = detectionCount != m_lastFovDetectionCount ||
                                   (detectionCount > 0 && sequence != m_lastFovSequence);
    const bool needsShow = !IsWindowVisible(m_fovHwnd);
    if (!regionChanged && !visualChanged && !detectionsChanged && !needsShow)
        return;

    // Layered-window uploads are intentionally capped. Rebuilding a DIB and
    // moving a topmost window at the 144 Hz UI rate caused input starvation
    // and visible ring flicker on some systems.
    const ULONGLONG now = GetTickCount64();
    if (!needsShow && now - m_lastFovRenderTick < 33)
        return;
    m_lastFovRenderTick = now;

    constexpr int pad = 8;
    const int width = captureW + pad * 2;
    const int height = captureH + pad * 2;
    std::vector<uint32_t> pixels(static_cast<size_t>(width) * height, 0);
    const uint8_t alpha = static_cast<uint8_t>(std::clamp(settings.overlayOpacity, 0.1f, 1.0f) * 235.0f);

    uint8_t ringR, ringG, ringB;
    uint8_t boxR, boxG, boxB;
    uint8_t lockR, lockG, lockB;
    uint8_t traceR, traceG, traceB;
    uint8_t dotR, dotG, dotB;
    uint8_t ctxR, ctxG, ctxB;
    argbToRgb(settings.colorFovRing, ringR, ringG, ringB);
    argbToRgb(settings.colorBoxes, boxR, boxG, boxB);
    argbToRgb(settings.colorLockedBox, lockR, lockG, lockB);
    argbToRgb(settings.colorTracer, traceR, traceG, traceB);
    argbToRgb(settings.colorHeadDot, dotR, dotG, dotB);
    argbToRgb(settings.colorContextRing, ctxR, ctxG, ctxB);

    const bool enhancedRings = settings.enhancedLowFov && pipeline->enhancedActive();
    const bool showContext = enhancedRings && settings.showContextWindowFov;
    // Lock geometry derives straight from the live setting every frame —
    // never from a capture-loop cache that can lag behind the slider.
    const float lockRadius = enhancedRings
        ? lowfov::radiusFor(std::clamp(settings.fovSize, 10, 600))
        : std::min(captureW, captureH) * 0.5f - 2.0f;

    if (settings.showFovRing)
    {
        const float cx = width * 0.5f;
        const float cy = height * 0.5f;
        const float radius = std::min(captureW, captureH) * 0.5f - 2.0f;
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const float dx = (x + 0.5f) - cx;
                const float dy = (y + 0.5f) - cy;
                const float edge = std::abs(std::sqrt(dx * dx + dy * dy) - radius);
                // The shadow belongs to the outer ring: skip it together with
                // the ring itself, or its dark outline leaks the hidden
                // context boundary.
                const bool drawOuter = !enhancedRings || showContext;
                if (drawOuter && edge < 3.2f)
                {
                    const float shadowCoverage = std::clamp(3.2f - edge, 0.0f, 1.0f);
                    putLayerPixel(pixels, width, height, x, y, 10, 12, 18,
                                  static_cast<uint8_t>(55.0f * shadowCoverage));
                }
                if (edge < 1.65f)
                {
                    // Enhanced: the outer boundary is the dim context ring
                    // (only when its visualization is on); the bright lock
                    // ring is drawn below at lockRadius.
                    const float whiteCoverage = std::clamp(1.65f - edge, 0.0f, 1.0f);
                    if (enhancedRings)
                    {
                        if (showContext)
                            putLayerPixel(pixels, width, height, x, y, ctxR, ctxG, ctxB,
                                          static_cast<uint8_t>(alpha * 0.5f * whiteCoverage));
                    }
                    else
                        putLayerPixel(pixels, width, height, x, y, ringR, ringG, ringB,
                                      static_cast<uint8_t>(alpha * whiteCoverage));
                }
                if (enhancedRings)
                {
                    const float lockEdge = std::abs(std::sqrt(dx * dx + dy * dy) - lockRadius);
                    if (lockEdge < 1.65f)
                    {
                        const float lockCoverage = std::clamp(1.65f - lockEdge, 0.0f, 1.0f);
                        putLayerPixel(pixels, width, height, x, y, ringR, ringG, ringB,
                                      static_cast<uint8_t>(alpha * lockCoverage));
                    }
                }
            }
        }
    }

    std::vector<Detection> detections;
    uint64_t seq = 0;
    pipeline->latestDetections(detections, seq);
    const int locked = pipeline->lockedTarget();
    if (settings.showTargetBoxes)
    {
        for (size_t i = 0; i < detections.size(); ++i)
        {
            const Detection& d = detections[i];
            const bool target = static_cast<int>(i) == locked;
            // Unconfirmed detections render gray so unstable boxes are visible
            // but clearly distrusted.
            const uint8_t r = target ? lockR : (d.confirmed ? boxR : 90);
            const uint8_t g = target ? lockG : (d.confirmed ? boxG : 90);
            const uint8_t b = target ? lockB : (d.confirmed ? boxB : 90);
            drawLayerRect(pixels, width, height,
                          pad + static_cast<int>(d.x), pad + static_cast<int>(d.y),
                          pad + static_cast<int>(d.x + d.width), pad + static_cast<int>(d.y + d.height),
                          r, g, b, alpha, target ? 2 : 1);
            if (settings.showHeadDot)
            {
                const ResolvedAimPoint point = resolveAimPoint(d, settings);
                const int hx = pad + static_cast<int>(point.x);
                const int hy = pad + static_cast<int>(point.y);
                for (int oy = -2; oy <= 2; ++oy)
                    for (int ox = -2; ox <= 2; ++ox)
                        if (ox * ox + oy * oy <= 4)
                            putLayerPixel(pixels, width, height, hx + ox, hy + oy, dotR, dotG, dotB, alpha);
            }
        }
    }
    if (settings.showTracerLines && locked >= 0 && locked < static_cast<int>(detections.size()))
    {
        const Detection& d = detections[static_cast<size_t>(locked)];
        const ResolvedAimPoint point = resolveAimPoint(d, settings);
        drawLayerLine(pixels, width, height, width / 2, height / 2,
                      pad + static_cast<int>(point.x), pad + static_cast<int>(point.y),
                      traceR, traceG, traceB, alpha, 2);
    }

    // Custom crosshair renders last so it stays clearly visible. Center is
    // the overlay center plus the visual-only offset; detection/FOV centers
    // are never touched.
    if (settings.crosshair.enabled)
    {
        sanitizeCrosshair(settings.crosshair);
        const CrosshairDraw xh = buildCrosshair(
            settings.crosshair,
            width * 0.5f + settings.crosshair.offsetX,
            height * 0.5f + settings.crosshair.offsetY);
        emitCrosshairLayer(pixels, width, height, xh.outline);
        emitCrosshairLayer(pixels, width, height, xh.main);
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    HDC memoryDc = CreateCompatibleDC(screenDc);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap && bits)
    {
        std::memcpy(bits, pixels.data(), pixels.size() * sizeof(uint32_t));
        HGDIOBJ old = SelectObject(memoryDc, bitmap);
        POINT dst{ region.left - pad, region.top - pad };
        SIZE size{ width, height };
        POINT src{ 0, 0 };
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(m_fovHwnd, screenDc, &dst, &size, memoryDc, &src, 0, &blend, ULW_ALPHA);
        SelectObject(memoryDc, old);
        if (!IsWindowVisible(m_fovHwnd)) ShowWindow(m_fovHwnd, SW_SHOWNOACTIVATE);
        m_lastFovSequence = sequence;
        m_lastFovVisualKey = visualKey;
        m_lastFovDetectionCount = detectionCount;
        m_lastFovRegion = region;
    }
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(memoryDc);
    ReleaseDC(nullptr, screenDc);
}

void App::setPanelVisible(bool visible)
{
    if (visible == m_panelRequested)
        return;
    m_panelRequested = visible;
    if (!visible)
    {
        RECT r{};
        GetWindowRect(m_hwnd, &r);
        m_panelAnchorX = r.left;
        m_panelAnchorY = r.top;
    }
    else if (!m_panelActuallyShown)
    {
        ShowWindow(m_hwnd, SW_SHOW);
        m_panelActuallyShown = true;
    }
}

void App::setWindowSize(int width, int height)
{
    if (!m_hwnd || (width == m_windowWidth && height == m_windowHeight))
        return;

    // Grow/shrink around the window's current centre so the startup stages
    // expand in place instead of jumping across the desktop.
    RECT current{};
    GetWindowRect(m_hwnd, &current);
    const int centerX = (current.left + current.right) / 2;
    const int centerY = (current.top + current.bottom) / 2;

    // Clamp against the work area of the monitor the window is actually on.
    // SPI_GETWORKAREA only reports the primary display, which would drag the
    // panel back to the primary monitor on every stage change.
    RECT work{};
    HMONITOR monitor = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info))
        work = info.rcWork;
    else
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);

    int left = centerX - width / 2;
    int top = centerY - height / 2;
    left = std::clamp(left, static_cast<int>(work.left), std::max<int>(work.left, work.right - width));
    top = std::clamp(top, static_cast<int>(work.top), std::max<int>(work.top, work.bottom - height));

    m_windowWidth = width;
    m_windowHeight = height;
    m_panelAnchorX = left;
    m_panelAnchorY = top;
    SetWindowPos(m_hwnd, nullptr, left, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    m_swapChainDirty = true;
}

void App::updatePanelAnimation()
{
    const ULONGLONG now = GetTickCount64();
    if (m_lastAnimationTick == 0) m_lastAnimationTick = now;
    const float dt = std::min(0.05f, static_cast<float>(now - m_lastAnimationTick) / 1000.0f);
    m_lastAnimationTick = now;
    const float target = m_panelRequested ? 1.0f : 0.0f;
    const float blend = 1.0f - std::exp(-dt * 16.0f);
    m_panelAnimation += (target - m_panelAnimation) * blend;
    if (std::abs(target - m_panelAnimation) < 0.008f)
        m_panelAnimation = target;

    if (m_panelActuallyShown && !m_nativeMove)
    {
        const float eased = m_panelAnimation * m_panelAnimation * (3.0f - 2.0f * m_panelAnimation);
        SetLayeredWindowAttributes(m_hwnd, 0, static_cast<BYTE>(255.0f * eased), LWA_ALPHA);
        SetWindowPos(m_hwnd, nullptr, m_panelAnchorX,
                     m_panelAnchorY + static_cast<int>((1.0f - eased) * 18.0f),
                     0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (!m_panelRequested && m_panelAnimation <= 0.0f)
        {
            ShowWindow(m_hwnd, SW_HIDE);
            m_panelActuallyShown = false;
        }
    }
}

void App::processHotkeys()
{
    const bool insertDown = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    if (insertDown && !m_insertWasDown)
        togglePanel();
    m_insertWasDown = insertDown;

    const bool f2Down = (GetAsyncKeyState(VK_F2) & 0x8000) != 0;
    if (f2Down && !m_f2WasDown && auth && auth->authenticated() &&
        pipeline && pipeline->running())
    {
        settings.trackingEnabled = !settings.trackingEnabled;
        pipeline->syncLiveSettings(settings);
        if (!settings.trackingEnabled)
            pipeline->aim().reset();
        Logger::info(std::string("F2: aim assist ") +
                     (settings.trackingEnabled ? "enabled" : "disabled"));
    }
    m_f2WasDown = f2Down;
}

bool App::chooseModelFile()
{
    wchar_t selected[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = m_hwnd;
    dialog.lpstrFilter = L"ONNX models (*.onnx)\0*.onnx\0All files (*.*)\0*.*\0\0";
    dialog.lpstrFile = selected;
    dialog.nMaxFile = static_cast<DWORD>(std::size(selected));
    dialog.lpstrTitle = L"Import UniverseAi model";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                   OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&dialog))
        return false;

    const std::filesystem::path path(selected);
    std::wstring extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), towlower);
    if (extension != L".onnx")
    {
        MessageBoxW(m_hwnd, L"Please select an ONNX (.onnx) model.",
                    L"UniverseAi", MB_OK | MB_ICONWARNING);
        return false;
    }

    settings.backend = "onnx";
    settings.modelPath = path.string();
    requestPipelineRestart();
    Logger::info("Selected custom model: " + path.filename().string());
    return true;
}

void App::useDefaultModel()
{
    settings.backend = "onnx";
    settings.modelPath = "reference-best.fp16.onnx";
    requestPipelineRestart();
    Logger::info("Selected default reference FP16 model");
}

std::string App::interceptionStatus()
{
    return InterceptionManager::statusText();
}

bool App::interceptionReady()
{
    return InterceptionManager::status() == InterceptionManager::Status::Ready ||
           (input && input->isReady());
}

void App::refreshInterceptionDriver(bool allowInstall)
{
    const std::filesystem::path dir = exeDir;
    std::thread([dir, allowInstall] {
        InterceptionManager::ensureInstalled(dir, allowInstall);
    }).detach();
}

bool App::testInterceptionMove(std::string& detail)
{
    // Held for the whole test so a concurrent input swap cannot destroy the
    // back end mid-move (use-after-free crash).
    std::lock_guard<std::mutex> lock(m_pipelineMutex);
    // Prefer the live pipeline input when it is ready so the test exercises
    // the exact path aim moves use. Otherwise probe via the manager.
    // Gamepad sticks don't move the desktop cursor: hold full-right for 2s
    // (camera must turn wherever a pad works), then recenter.
    if (input && input->isReady() && input->transport() == "ViGEm Xbox 360")
    {
        input->holdTest(2000);
        const std::string verdict = input->selfTest();
        detail = "Stick held full-right 2s, recentered. " + verdict;
        Logger::info(std::string("gamepad: UI test move -> ") + detail);
        return true;
    }
    if (input && input->isReady())
    {
        POINT before{};
        POINT after{};
        GetCursorPos(&before);
        input->moveRelative(50, 0);
        Sleep(120);
        GetCursorPos(&after);
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "Driver move sent (+50,+0). Cursor %+d,%+d.",
                      after.x - before.x, after.y - before.y);
        detail = buf;
        Logger::info(std::string("interception: UI test move -> ") + detail);
        return true;
    }
    return InterceptionManager::testMove50px(exeDir, detail);
}

bool App::switchInputMethod(std::string& detail)
{
    // The inference thread reads the input pointer inside tick(). Swapping
    // it live raced and crashed — so stop the pipeline, swap, restart.
    // Serialized with restartPipeline(): both run stop()/start() sequences
    // that must never interleave (or threads get launched twice).
    // NOTE: no GUI calls in here — this runs on a background thread.
    std::lock_guard<std::mutex> lock(m_pipelineMutex);
    const bool wasRunning = pipeline && pipeline->running();
    if (wasRunning)
        pipeline->stop();

    auto backend = createInput(settings);
    const bool ready = backend && backend->isReady();
    const std::string method = settings.inputMethod;

    input = std::move(backend);
    if (pipeline)
        pipeline->setInput(input.get());
    if (wasRunning && !pipeline->start())
        Logger::error("app: pipeline failed to restart after input switch");

    if (ready)
        detail = "Input method: " + method + " (READY).";
    else
        detail = "Input method: " + method + " (OFFLINE - backend unavailable).";
    Logger::info(std::string("app: ") + detail);
    return ready;
}

// Game auto-load machinery removed (Arduino era: no drivers to load).

// Game auto-load machinery removed (Arduino era: no drivers to load).

void App::restartPipeline()
{
    std::lock_guard<std::mutex> lock(m_pipelineMutex);
    if (!pipeline)
        return;
    pipeline->stop();
    settings.captureWidth = settings.fovSize;
    settings.captureHeight = settings.fovSize;
    pipeline->start();
    resizeDebugWindow(settings.fovSize);
    m_lastDebugFrameSequence = 0;
    m_lastDebugDetectionSequence = 0;
    m_restartRequested = false;
}

void App::resizeSwapChain()
{
    if (!m_swapChain || !m_device || !m_context)
        return;

    if (m_rtv) { m_rtv->Release(); m_rtv = nullptr; }
    m_context->OMSetRenderTargets(0, nullptr, nullptr);

    DXGI_SWAP_CHAIN_DESC desc{};
    m_swapChain->GetDesc(&desc);
    m_swapChain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, desc.Flags);

    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(m_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                         reinterpret_cast<void**>(&backBuffer))))
    {
        m_device->CreateRenderTargetView(backBuffer, nullptr, &m_rtv);
        backBuffer->Release();
    }
    m_swapChainDirty = false;
}

void App::updatePreviewTexture(const Frame& frame, uint64_t seq)
{
    if (frame.empty() || !m_device || !m_context)
        return;
    if (seq == m_previewSeq && m_previewTex)
        return;

    const int w = frame.width;
    const int h = frame.height;

    if (!m_previewTex || m_previewW != w || m_previewH != h)
    {
        if (m_previewSrv) { m_previewSrv->Release(); m_previewSrv = nullptr; }
        if (m_previewTex) { m_previewTex->Release(); m_previewTex = nullptr; }

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(w);
        desc.Height = static_cast<UINT>(h);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &m_previewTex)))
            return;

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = desc.Format;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = 1;
        if (FAILED(m_device->CreateShaderResourceView(m_previewTex, &srvDesc, &m_previewSrv)))
            return;

        m_previewW = w;
        m_previewH = h;
    }

    // BGRA -> RGBA copy into the dynamic texture.
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(m_context->Map(m_previewTex, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        return;

    const uint8_t* src = frame.data.data();
    uint8_t* dst = static_cast<uint8_t*>(mapped.pData);
    const size_t srcPitch = frame.pitchBytes();
    const size_t dstPitch = mapped.RowPitch;

    for (int y = 0; y < h; ++y)
    {
        const uint8_t* srow = src + y * srcPitch;
        uint8_t* drow = dst + y * dstPitch;
        for (int x = 0; x < w; ++x)
        {
            drow[x * 4 + 0] = srow[x * 4 + 2]; // R <- B
            drow[x * 4 + 1] = srow[x * 4 + 1]; // G
            drow[x * 4 + 2] = srow[x * 4 + 0]; // B <- R
            drow[x * 4 + 3] = 255;
        }
    }
    m_context->Unmap(m_previewTex, 0);
    m_previewSeq = seq;
}

void App::cleanupDeviceResources()
{
    if (m_previewSrv) { m_previewSrv->Release(); m_previewSrv = nullptr; }
    if (m_previewTex) { m_previewTex->Release(); m_previewTex = nullptr; }
    if (m_rtv) { m_rtv->Release(); m_rtv = nullptr; }
    if (m_swapChain) { m_swapChain->Release(); m_swapChain = nullptr; }
    if (m_context) { m_context->Release(); m_context = nullptr; }
    if (m_device) { m_device->Release(); m_device = nullptr; }
}

int App::run()
{
    // Resolve paths relative to the exe directory.
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    exeDir = std::filesystem::path(buf).parent_path();
    configPath = exeDir / "config.json";
    settings.load(configPath);

    if (!createWindow())
    {
        Logger::error("Failed to create window");
        return 1;
    }
    if (!createDeviceResources())
    {
        Logger::error("Failed to create device resources");
        return 1;
    }

    ShowWindow(m_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(m_hwnd);
    resizeSwapChain();

    // Initialize licensing in the background so network latency never stalls
    // the Win32/ImGui message pump. The vision pipeline starts only after a
    // license is accepted.
    auth = std::make_unique<KeyAuthClient>();
    auth->start();

    // Wire up the pipeline, but keep capture/model/input idle behind the
    // authentication gate.
    pipeline = std::make_unique<VisionPipeline>();
    pipeline->setSettings(&settings);

    bool pipelineStarted = false;

    // One-millisecond timer granularity keeps optional 240-1000 FPS caps from
    // collapsing to the default ~15.6 ms Windows scheduler interval.
    timeBeginPeriod(1);

    bool running = true;
    while (running && !wantExit)
    {
        if (!auth || !auth->authenticated())
        {
            if (m_debugHwnd && IsWindowVisible(m_debugHwnd))
                ShowWindow(m_debugHwnd, SW_HIDE);
            if (m_fovHwnd && IsWindowVisible(m_fovHwnd))
                ShowWindow(m_fovHwnd, SW_HIDE);
        }
        if (!pipelineStarted && auth && auth->authenticated())
        {
            if (!m_debugHwnd && !createDebugWindow())
                Logger::error("app: failed to create authenticated FOV debug window");
            if (!m_fovHwnd && !createFovOverlay())
                Logger::error("app: failed to create authenticated visual overlay");

            // Post-auth gate: silent driver health check in the background
            // (stages <exe>/interception/, never installs). Installing stays
            // an explicit UI action so no UAC prompt appears uninvited.
            {
                const std::filesystem::path dir = exeDir;
                std::thread([dir] {
                    InterceptionManager::ensureInstalled(dir, false);
                }).detach();
            }

            auto inputBackend = createInput(settings);
            pipeline->setInput(inputBackend.get());
            input = std::move(inputBackend);
            pipeline->start();
            pipelineStarted = true;
            Logger::info("app: authentication accepted; pipeline started");
            setDebugVisible(settings.showScreenCapture);
        }
        if (pipelineStarted)
            pipeline->syncLiveSettings(settings);
        {
            int wantWidth = m_windowWidth;
            int wantHeight = m_windowHeight;
            ui::desiredWindowSize(this, wantWidth, wantHeight);
            setWindowSize(wantWidth, wantHeight);
        }
        processHotkeys();
        updatePanelAnimation();
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running)
            break;

        if (m_swapChainDirty)
            resizeSwapChain();

        if (m_restartRequested && pipelineStarted)
            restartPipeline();

        // The AI fresh-frame cap belongs to the capture thread. UI pacing is
        // controlled independently by VSync so disabling the AI cap is real.
        renderFrame();

        if (settings.vsync)
            m_swapChain->Present(1, 0);
        else
            m_swapChain->Present(0, DXGI_PRESENT_ALLOW_TEARING);

        if (pipelineStarted)
        {
            renderDebugWindow();
            renderFovOverlay();
        }
    }

    timeEndPeriod(1);
    {
        std::lock_guard<std::mutex> lock(m_pipelineMutex);
        if (pipelineStarted)
            pipeline->stop();
    }
    return 0;
}

void App::renderFrame()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    ui::draw(this);

    ImGui::Render();
    if (!m_rtv)
        return;

    const float clearColor[4] = { 0.031f, 0.039f, 0.071f, 1.0f }; // #080A12
    m_context->OMSetRenderTargets(1, &m_rtv, nullptr);
    m_context->ClearRenderTargetView(m_rtv, clearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

} // namespace ua

#pragma once

#include "core/config.h"
#include "auth/keyauth_client.h"
#include "input/iinput.h"
#include "pipeline/vision_pipeline.h"

#include <windows.h>
#include <d3d11.h>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

namespace ua
{

// Win32 + DirectX 11 + Dear ImGui application. Owns the window, swap chain,
// ImGui context, settings, input back end, pipeline and the render loop.
class App
{
public:
    App() = default;
    ~App();

    int run();

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    bool createWindow();
    bool createDeviceResources();
    void cleanupDeviceResources();
    void resizeSwapChain();
    void renderFrame();

public:
    // Owned subsystems (accessed by ui.cpp).
    Settings settings;
    std::filesystem::path exeDir;
    std::filesystem::path configPath;
    std::unique_ptr<VisionPipeline> pipeline;
    std::unique_ptr<IInput> input;
    std::unique_ptr<KeyAuthClient> auth;
    bool wantExit = false;

    ID3D11Device* device() const { return m_device; }
    ID3D11DeviceContext* context() const { return m_context; }
    ID3D11ShaderResourceView* previewSrv() const { return m_previewSrv; }
    int previewWidth() const { return m_previewW; }
    int previewHeight() const { return m_previewH; }
    void updatePreviewTexture(const Frame& frame, uint64_t seq);

    HWND hwnd() const { return m_hwnd; }
    bool panelVisible() const { return m_panelRequested; }
    void setPanelVisible(bool visible);
    void togglePanel() { setPanelVisible(!m_panelRequested); }
    void setDebugVisible(bool visible);
    void setStreamProof(bool enabled);
    void updateFovSize(int side);
    bool chooseModelFile();
    void useDefaultModel();
    void requestPipelineRestart() { m_restartRequested = true; }
    // Resizes the window around its current centre (loader -> unlock -> panel).
    void setWindowSize(int width, int height);
    // Interception driver health (backed by InterceptionManager).
    std::string interceptionStatus();
    bool interceptionReady();
    void refreshInterceptionDriver(bool allowInstall);
    bool testInterceptionMove(std::string& detail);
    // Rebuilds the input back end from settings.inputMethod and re-points
    // the live pipeline at it. Called by the UI method switch; pipeline is
    // stopped for the swap so the aim thread never races it.
    // Returns true when the new back end is ready.
    bool switchInputMethod(std::string& detail);

private:
    static LRESULT CALLBACK debugWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK fovWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    bool createDebugWindow();
    bool createFovOverlay();
    void resizeDebugWindow(int side);
    void renderDebugWindow();
    void renderFovOverlay();
    void cleanupDebugResources();
    void cleanupFovOverlay();
    void updatePanelAnimation();
    void processHotkeys();
    void restartPipeline();

    HWND m_hwnd = nullptr;
    WNDCLASSEXW m_wc{};
    int m_windowWidth = 0;
    int m_windowHeight = 0;
    HICON m_iconLarge = nullptr;
    HICON m_iconSmall = nullptr;
    WNDCLASSEXW m_debugWc{};
    WNDCLASSEXW m_fovWc{};

    ID3D11Device* m_device = nullptr;
    ID3D11DeviceContext* m_context = nullptr;
    IDXGISwapChain* m_swapChain = nullptr;
    ID3D11RenderTargetView* m_rtv = nullptr;
    D3D_FEATURE_LEVEL m_featureLevel{};

    ID3D11Texture2D* m_previewTex = nullptr;
    ID3D11ShaderResourceView* m_previewSrv = nullptr;
    int m_previewW = 0;
    int m_previewH = 0;
    uint64_t m_previewSeq = 0;

    bool m_swapChainDirty = false;
    bool m_restartRequested = false;

    // Serializes pipeline stop/start/swap against restarts and the TEST
    // button so threads never interleave them.
    std::mutex m_pipelineMutex;

    HWND m_debugHwnd = nullptr;
    IDXGISwapChain* m_debugSwapChain = nullptr;
    int m_debugSide = 0;
    uint64_t m_lastDebugFrameSequence = 0;
    uint64_t m_lastDebugDetectionSequence = 0;
    uint64_t m_lastDebugVisualKey = 0;
    HWND m_fovHwnd = nullptr;
    ULONGLONG m_lastFovRenderTick = 0;
    uint64_t m_lastFovSequence = ~uint64_t{ 0 };
    uint64_t m_lastFovVisualKey = 0;
    int m_lastFovDetectionCount = -1;
    RECT m_lastFovRegion{};

    bool m_panelRequested = true;
    bool m_panelActuallyShown = true;
    float m_panelAnimation = 1.0f;
    ULONGLONG m_lastAnimationTick = 0;
    int m_panelAnchorX = 0;
    int m_panelAnchorY = 0;
    bool m_insertWasDown = false;
    bool m_f2WasDown = false;
    bool m_nativeMove = false;
    int m_dragOffsetX = 0;
    int m_dragOffsetY = 0;
};

} // namespace ua

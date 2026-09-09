#include "gui/ui.h"

#include "gui/app.h"
#include "gui/ui_theme.h"
#include "gui/ui_widgets.h"
#include "gui/ui_icons.h"
#include "auth/keyauth_client.h"
#include "capture/game_capture.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace ua
{
namespace ui
{

double nowMs()
{
    static LARGE_INTEGER freq{};
    static const bool init = [] { QueryPerformanceFrequency(&freq); return true; }();
    (void)init;
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart * 1000.0 / static_cast<double>(freq.QuadPart);
}

namespace
{

// ---- window chrome metrics -------------------------------------------------
constexpr float kTitleBarHeight = 44.0f;
constexpr float kSidebarWidth   = 78.0f;
constexpr float kFooterHeight   = 24.0f;
constexpr float kPagePadding    = 14.0f;
// Below this content width the two-column blocks fold into one column.
constexpr float kTwoColumnMin   = 420.0f;

// Startup stages. Each one asks for its own window footprint so the launcher
// stays compact and only the control panel is full size.
enum class Stage
{
    Loading,
    Unlock,
    Main,
};

Stage stageOf(App* app)
{
    // Mirrors the authentication gate exactly; it never drives auth itself.
    if (app->auth && app->auth->authenticated())
        return Stage::Main;
    if (!app->auth || app->auth->state() == KeyAuthClient::State::Starting)
        return Stage::Loading;
    return Stage::Unlock;
}

// Places cards side by side while there is room, and stacks them when there
// is not, so the layout survives a narrower window without horizontal scroll.
struct Grid
{
    bool table = false;

    Grid(const char* id, int columns)
    {
        table = ImGui::GetContentRegionAvail().x >= kTwoColumnMin;
        if (table)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8, 0));
            ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingStretchSame);
            ImGui::TableNextColumn();
        }
    }
    Grid(const Grid&) = delete;
    Grid& operator=(const Grid&) = delete;

    void next()
    {
        if (table)
            ImGui::TableNextColumn();
    }

    ~Grid()
    {
        if (table)
        {
            ImGui::EndTable();
            ImGui::PopStyleVar();
        }
    }
};

void gap(float height = 8.0f)
{
    ImGui::Dummy(ImVec2(0.0f, height));
}

// Static label cell, used as the left half of a split control.
void labelChip(const char* text, float width, float height)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), pal.cardHi, 8.0f);
    dl->AddRect(start, ImVec2(start.x + width, start.y + height), pal.border, 8.0f);
    const ImVec2 size = trackedTextSize(text, FontSize::hint, 1.1f);
    ImGui::SetCursorScreenPos(ImVec2(start.x + (width - size.x) * 0.5f,
                                     start.y + (height - size.y) * 0.5f));
    trackedText(text, FontSize::hint, pal.textMuted, 1.1f);
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, height));
}

std::string keyName(int vk)
{
    switch (vk)
    {
        case VK_LBUTTON: return "LEFT MOUSE";
        case VK_RBUTTON: return "RIGHT MOUSE";
        case VK_MBUTTON: return "MIDDLE MOUSE";
        case VK_XBUTTON1: return "MOUSE SIDE 1";
        case VK_XBUTTON2: return "MOUSE SIDE 2";
        case VK_SHIFT: return "SHIFT";
        case VK_CONTROL: return "CTRL";
        case VK_MENU: return "ALT";
        case VK_SPACE: return "SPACE";
        case VK_ESCAPE: return "ESC";
        default: break;
    }
    UINT scan = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    if (vk == VK_LEFT || vk == VK_UP || vk == VK_RIGHT || vk == VK_DOWN ||
        vk == VK_PRIOR || vk == VK_NEXT || vk == VK_END || vk == VK_HOME ||
        vk == VK_INSERT || vk == VK_DELETE)
        scan |= 0x100;
    char name[64]{};
    if (GetKeyNameTextA(static_cast<LONG>(scan << 16), name, static_cast<int>(sizeof(name))) > 0)
        return name;
    char fallback[16]{};
    std::snprintf(fallback, sizeof(fallback), "KEY 0x%02X", vk);
    return fallback;
}

bool anyKeyDown()
{
    for (int vk = 1; vk < 255; ++vk)
        if ((GetAsyncKeyState(vk) & 0x8000) != 0)
            return true;
    return false;
}

int pressedBindingKey()
{
    static const int preferred[] = {
        VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2, VK_LBUTTON,
        VK_SHIFT, VK_CONTROL, VK_MENU
    };
    for (int vk : preferred)
        if ((GetAsyncKeyState(vk) & 0x8000) != 0)
            return vk;
    for (int vk = 8; vk < 255; ++vk)
    {
        if (vk == VK_ESCAPE || vk == VK_LBUTTON || vk == VK_RBUTTON ||
            vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2 ||
            vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU)
            continue;
        if ((GetAsyncKeyState(vk) & 0x8000) != 0)
            return vk;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Window chrome
// ---------------------------------------------------------------------------

// Control panel backdrop: flat, with one almost-invisible orbital watermark.
// The animated space scene belongs to the startup screens only.
void drawMainBackdrop()
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 max(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());

    dl->AddRectFilled(min, max, pal.bg);
    dl->AddRectFilledMultiColor(min, ImVec2(max.x, min.y + 220.0f),
                                pal.bgAlt, pal.bgAlt, pal.bg, pal.bg);
    icon::drawLogo(dl, ImVec2(max.x - 52.0f, min.y + kTitleBarHeight + 62.0f), 76.0f,
                   pal.accent, pal.accentBright, 0.045f, false);
}

// Startup backdrop: drifting starfield plus a slowly turning black hole,
// anchored off the lower-right corner so it is partly outside the window.
void drawSpaceBackdrop()
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 max(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
    const float width = max.x - min.x;
    const float height = max.y - min.y;

    dl->AddRectFilled(min, max, pal.bg);
    icon::drawStarfield(dl, min, max, ImGui::GetIO().DeltaTime);
    // Anchored low-right so the horizon is only partly inside the window.
    icon::drawBlackHole(dl, ImVec2(min.x + width * 0.84f, min.y + height * 0.90f),
                        width * 0.46f, static_cast<float>(ImGui::GetTime()),
                        pal.accent, pal.accentBright, 0.70f);
    // Vignette towards the top so the centred content keeps its contrast.
    dl->AddRectFilledMultiColor(min, ImVec2(max.x, min.y + height * 0.55f),
                                IM_COL32(8, 10, 18, 190), IM_COL32(8, 10, 18, 190),
                                IM_COL32(8, 10, 18, 0), IM_COL32(8, 10, 18, 0));
}

// Window controls. Kept clear of the drag region handled in app.cpp.
void drawWindowControls(App* app)
{
    const float width = ImGui::GetWindowWidth();
    ImGui::SetCursorPos(ImVec2(width - 70.0f, 10.0f));
    if (button("minimize", "", ImVec2(28.0f, 24.0f), ButtonKind::Ghost, icon::Minimize))
        app->setPanelVisible(false);
    ImGui::SetCursorPos(ImVec2(width - 38.0f, 10.0f));
    if (button("close", "", ImVec2(28.0f, 24.0f), ButtonKind::Danger, icon::Close))
        app->wantExit = true;
}

void drawTitleBar(App* app)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowWidth();

    dl->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + kTitleBarHeight),
                      IM_COL32(11, 14, 24, 235));
    dl->AddLine(ImVec2(origin.x, origin.y + kTitleBarHeight),
                ImVec2(origin.x + width, origin.y + kTitleBarHeight), pal.border);

    const float centerY = kTitleBarHeight * 0.5f;
    icon::drawLogo(dl, ImVec2(origin.x + 28.0f, origin.y + centerY), 14.0f,
                   pal.accent, pal.accentBright, 1.0f, true);

    // Single line, vertically centred against the mark.
    const ImVec2 wordmark = trackedTextSize("UNIVERSE", 13.5f, 2.2f);
    ImGui::SetCursorPos(ImVec2(48.0f, centerY - wordmark.y * 0.5f));
    trackedText("UNIVERSE", 13.5f, pal.text, 2.2f);

    drawWindowControls(app);
}

int drawSidebar(int page)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float height = ImGui::GetWindowHeight();

    dl->AddRectFilled(ImVec2(origin.x, origin.y + kTitleBarHeight),
                      ImVec2(origin.x + kSidebarWidth, origin.y + height),
                      IM_COL32(11, 14, 24, 200));
    dl->AddLine(ImVec2(origin.x + kSidebarWidth, origin.y + kTitleBarHeight),
                ImVec2(origin.x + kSidebarWidth, origin.y + height), pal.border);

    struct Entry { const char* id; const char* label; icon::Id glyph; };
    static const Entry entries[] = {
        { "nav_aim",    "AIM",    icon::Aim },
        { "nav_visual", "VISUAL", icon::Eye },
        { "nav_setup",  "SETUP",  icon::Gear },
    };

    float y = kTitleBarHeight + 12.0f;
    for (int i = 0; i < 3; ++i)
    {
        ImGui::SetCursorPos(ImVec2(0.0f, y));
        if (navItem(entries[i].id, entries[i].label, entries[i].glyph, i == page,
                    kSidebarWidth, 60.0f))
            page = i;
        y += 64.0f;
    }

    ImGui::SetCursorPos(ImVec2(23.0f, height - 36.0f));
    trackedText("v1.0", FontSize::micro, pal.textMuted, 1.0f);
    return page;
}

void drawFooter()
{
    ImGui::SetCursorPos(ImVec2(kSidebarWidth + kPagePadding,
                               ImGui::GetWindowHeight() - kFooterHeight + 5.0f));
    trackedText("INSERT  SHOW / HIDE", FontSize::micro, pal.textMuted, 1.1f);
}

// Page title plus its compact secondary navigation.
void pageChrome(const char* title, const char* id, const char* const* tabs, int count, int* tab)
{
    trackedText(title, FontSize::pageTitle, pal.text, 2.2f);
    gap(5.0f);
    subTabs(id, tabs, count, tab);
    gap(3.0f);
}

// ---------------------------------------------------------------------------
// AIM
// ---------------------------------------------------------------------------
void drawAimGeneral(App* app)
{
    Settings& s = app->settings;
    const bool running = app->pipeline && app->pipeline->running();
    const int locked = app->pipeline ? app->pipeline->lockedTarget() : -1;
    const bool inputReady = app->input && app->input->isReady();
    const bool ready = running && s.trackingEnabled && inputReady;
    const bool live = ready && app->pipeline->aim().activationActive();
    const bool armed = ready && s.holdToActivate && !live;

    beginCard("card_master");
    {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float available = ImGui::GetContentRegionAvail().x;

        statusDot(live ? pal.success : (armed ? pal.warning : pal.textMuted), live);
        ImGui::SameLine(0.0f, 7.0f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f);
        trackedText("AIM ASSIST", FontSize::cardTitle, pal.text, 1.25f);

        ImGui::SetCursorScreenPos(ImVec2(start.x + available - Metric::toggleWidth, start.y));
        toggle("master", &s.trackingEnabled, pal.success);

        const char* state = live ? "ACTIVE" : (armed ? "READY" : (s.trackingEnabled ? "IDLE" : "OFF"));
        const ImU32 stateColor = live ? pal.success : (armed ? pal.warning : pal.textMuted);
        const ImVec2 badgeSize = trackedTextSize(state, FontSize::micro, 0.9f);
        ImGui::SetCursorScreenPos(ImVec2(start.x + available - Metric::toggleWidth - 12.0f -
                                             badgeSize.x - 27.0f,
                                         start.y + 1.0f));
        statusBadge(state, stateColor, live);

        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 24.0f));
        mutedText("F2 toggles aim assist globally");
        gap(4.0f);

        char fov[24]{};
        std::snprintf(fov, sizeof(fov), "%d PX", s.fovSize);
        const char* labels[] = { "TARGET", "INPUT", "MODEL", "FOV" };
        const char* values[] = {
            locked >= 0 ? "LOCKED" : "NONE",
            inputReady ? "READY" : "OFFLINE",
            (app->pipeline && app->pipeline->engineReady()) ? "LOADED" : "ERROR",
            fov,
        };
        telemetryStrip(labels, values, 4);
    }
    endCard();

    gap();

    beginCard("card_mode");
    {
        cardHeader("mode_help", icon::Aim, "AIM ASSIST MODE", nullptr,
                   "Auto keeps assisting whenever a target is confirmed. Hold only assists while the bound key is held down.");

        static const char* modes[] = { "AUTO", "HOLD" };
        int mode = s.holdToActivate ? 1 : 0;
        if (segmented("mode", modes, 2, &mode))
            s.holdToActivate = mode == 1;

        gap(6.0f);

        static bool waitingForKey = false;
        static bool waitingForRelease = false;
        if (s.holdToActivate)
        {
            const float available = ImGui::GetContentRegionAvail().x;
            const float half = (available - 7.0f) * 0.5f;
            labelChip("BIND TO KEY", half, Metric::buttonHeight);
            ImGui::SameLine(0.0f, 7.0f);

            const std::string bindLabel = waitingForKey ? "PRESS ANY KEY" : keyName(s.holdVirtualKey);
            if (button("bind", bindLabel.c_str(), ImVec2(-1.0f, Metric::buttonHeight),
                       ButtonKind::Secondary))
            {
                waitingForKey = true;
                waitingForRelease = true;
            }
            if (waitingForKey)
            {
                if (waitingForRelease)
                {
                    if (!anyKeyDown()) waitingForRelease = false;
                }
                else if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0)
                    waitingForKey = false;
                else if (const int vk = pressedBindingKey(); vk != 0)
                {
                    s.holdVirtualKey = vk;
                    waitingForKey = false;
                }
            }
        }
        else
        {
            waitingForKey = false;
            secondaryText("Auto confirms a target across 2 fresh frames.");
        }
    }
    endCard();

    gap();

    beginCard("card_lowfov");
    {
        cardHeader("lowfov", icon::Eye, "LOW-FOV DETECTION");
        toggleRow("enhanced_lowfov", "Enhanced Low-FOV Detection", nullptr,
                  &s.enhancedLowFov, pal.success);
        statusBadge("RECOMMENDED FOR FPS GAMES", pal.success);
        gap(4.0f);
        ImGui::BeginDisabled(!s.enhancedLowFov);
        toggleRow("show_context", "Show Context Window FOV",
                  "Draws the grey 300 context ring. Visualization only.",
                  &s.showContextWindowFov, pal.success);
        ImGui::EndDisabled();
    }
    endCard();
}

void drawAimTargeting(App* app)
{
    Settings& s = app->settings;

    beginCard("card_targeting");
    {
        cardHeader("targeting", icon::Gear, "TARGETING");
        if (sliderInt("fov_capture", "FOV capture", &s.fovSize, 10, 600,
                      "Drag right for a larger capture/search area. Drag left for a smaller area with less preprocessing work."))
            app->updateFovSize(s.fovSize);
        sliderInt("response_speed", "Response speed", &s.trackingSpeed, 1, 300,
                  "Drag right for a faster response and larger movement per frame. Drag left for slower, more controlled movement. The extended range reaches 300%.");
        sliderInt("target_damp", "Target damp", &s.trackingDamp, 0, 200,
                  "Drag right for stronger braking near the target and less overshoot. Drag left for less braking and a more immediate response.");
        sliderInt("ai_confidence", "AI confidence", &s.confidenceThreshold, 10, 99,
                  "Drag right: stricter, fewer false targets. Drag left: more sensitive, but may accept noise.");

        gap(2.0f);
        divider();

        sectionHeader("aim_zone_help", "AIM ZONE",
                      "Choose the base location inside the detected box: Head is highest, Chest is upper-middle, and Body is near the center.");

        static const char* zones[] = { "HEAD", "CHEST", "BODY" };
        int zone = std::clamp(s.aimZone, 0, 2);
        if (segmented("aim_zone", zones, 3, &zone, 30.0f))
            s.aimZone = zone;

        gap(7.0f);
        sliderInt("vertical_offset", "Vertical offset", &s.aimOffsetY, -150, 150,
                  "Drag right to move the actual aim point down. Drag left to move it up. This is a direct pixel offset.");
    }
    endCard();
}

void drawAimTrigger(App* app)
{
    Settings& s = app->settings;

    beginCard("card_trigger");
    {
        cardHeader("trigger", icon::Trigger, "TRIGGER");
        toggleRow("trigger_enabled", "Trigger", "Shoots when a detection covers the crosshair",
                  &s.triggerEnabled, pal.danger);
        sliderInt("shot_delay", "Shot delay", &s.triggerDelayMs, 0, 250,
                  "Delay before and between shots. Move left for faster firing; move right for a more deliberate response.");
        mutedText("Off by default. Clicking is blocked while this menu is focused.");
    }
    endCard();
}

void drawAimPage(App* app)
{
    // Per-page tab state. Each page owns its own variable, so switching pages
    // can never make one page read another page's index.
    static int tab = 0;
    static const char* tabs[] = { "GENERAL", "TARGETING", "TRIGGER" };
    constexpr int kCount = static_cast<int>(std::size(tabs));
    tab = std::clamp(tab, 0, kCount - 1);
    pageChrome("AIM", "aim_tabs", tabs, kCount, &tab);

    // Each subsection gets its own ID scope, so repeated labels across tabs can
    // never collide even when two tabs are built from the same components.
    switch (tab)
    {
        case 0: ImGui::PushID("general");   drawAimGeneral(app);   ImGui::PopID(); break;
        case 1: ImGui::PushID("targeting"); drawAimTargeting(app); ImGui::PopID(); break;
        default: ImGui::PushID("trigger");  drawAimTrigger(app);   ImGui::PopID(); break;
    }
}

// ---------------------------------------------------------------------------
// VISUAL
// ---------------------------------------------------------------------------
void drawVisualOverlay(App* app)
{
    Settings& s = app->settings;

    beginCard("card_elements");
    {
        cardHeader("elements", icon::Eye, "ON-SCREEN VISUALS");
        toggleRow("boxes", "Target boxes", nullptr, &s.showTargetBoxes, pal.success);
        toggleRow("tracer", "Locked tracer", nullptr, &s.showTracerLines, pal.accent);
        toggleRow("ring", "Show FOV circle", nullptr, &s.showFovRing, pal.success);
        toggleRow("crosshair", "Crosshair", nullptr, &s.showCrosshair, pal.accent);
        toggleRow("head", "Head marker", nullptr, &s.showHeadDot, pal.accent);
    }
    endCard();

    gap();

    beginCard("card_paint");
    {
        cardHeader("paint", icon::Palette, "OVERLAY PAINT");
        sliderFloat("opacity", "Opacity", &s.overlayOpacity, 0.10f, 1.0f,
                    "Drag right: make FOV and target visuals more opaque. Drag left: make them more transparent.");
        gap(3.0f);
        {
            Grid grid("colors", 2);
            colorSwatch("color_fov", "FOV circle", &s.colorFovRing);
            colorSwatch("color_boxes", "Target boxes", &s.colorBoxes);
            colorSwatch("color_locked", "Locked box", &s.colorLockedBox);
            grid.next();
            colorSwatch("color_tracer", "Locked tracer", &s.colorTracer);
            colorSwatch("color_cross", "Crosshair", &s.colorCrosshair);
            colorSwatch("color_head", "Head marker", &s.colorHeadDot);
            colorSwatch("color_context", "Context ring", &s.colorContextRing);
        }
        mutedText("Updates live on both overlay windows.");
    }
    endCard();
}

void drawVisualDebug(App* app)
{
    Settings& s = app->settings;

    beginCard("card_debug");
    {
        cardHeader("debug", icon::Window, "FOV DEBUG WINDOW");
        bool debugVisible = s.showScreenCapture;
        if (toggleRow("debug_window", "FOV debug window", "Opens a separate square capture preview",
                      &debugVisible, pal.accent))
            app->setDebugVisible(debugVisible);
        toggleRow("debug_overlay", "Debug annotations", "Draw boxes and markers inside the preview",
                  &s.showDebugOverlay, pal.accent);

        char size[32]{};
        std::snprintf(size, sizeof(size), "%d x %d PX", s.fovSize, s.fovSize);
        const char* labels[] = { "PREVIEW", "ANNOTATIONS" };
        const char* values[] = { size, s.showDebugOverlay ? "ON" : "OFF" };
        telemetryStrip(labels, values, 2);
        mutedText("The preview window is disabled on first launch.");
    }
    endCard();
}

void drawVisualPerformance(App* app)
{
    Settings& s = app->settings;

    beginCard("card_performance");
    {
        cardHeader("performance", icon::Bolt, "PERFORMANCE");
        toggleRow("vsync", "VSync", "Sync menu/debug presentation to the monitor refresh",
                  &s.vsync, pal.accent);
        bool streamProof = s.streamProof;
        if (toggleRow("stream_proof", "Stream proof",
                      "Hide UI, debug preview and FOV visuals from screen capture",
                      &streamProof, pal.accent))
            app->setStreamProof(streamProof);
        toggleRow("max_fps_toggle", "Fresh-frame limit",
                  "Software cap for captured frames; VSync is separate",
                  &s.maxFpsEnabled, pal.accent);
        toggleRow("fast_resize", "Fast AI resize",
                  "Maximum throughput; turn off for smoother bilinear model input",
                  &s.fastPreprocess, pal.success);

        if (s.maxFpsEnabled)
        {
            sliderInt("max_ai_fps", "Max AI FPS", &s.fpsCap, 30, 1000,
                      "Drag right: allow more frames per second and more CPU/GPU use. Drag left: reduce load and power use.");
        }
        else
        {
            warningText("No software cap - the display or game source can still be the limit.");
            gap(3.0f);
        }

        char screen[24]{}, ai[24]{}, capacity[24]{};
        std::snprintf(screen, sizeof(screen), "%.0f", app->pipeline->captureFps());
        std::snprintf(ai, sizeof(ai), "%.0f", app->pipeline->inferenceFps());
        std::snprintf(capacity, sizeof(capacity), "%.0f", app->pipeline->processingCapacityFps());
        const char* labels[] = { "SCREEN", "AI", "CAPACITY" };
        const char* values[] = { screen, ai, capacity };
        telemetryStrip(labels, values, 3);
    }
    endCard();
}

void drawVisualPage(App* app)
{
    static int tab = 0;
    static const char* tabs[] = { "OVERLAY", "DEBUG", "PERFORMANCE" };
    constexpr int kCount = static_cast<int>(std::size(tabs));
    tab = std::clamp(tab, 0, kCount - 1);
    pageChrome("VISUAL", "visual_tabs", tabs, kCount, &tab);

    switch (tab)
    {
        case 0: ImGui::PushID("overlay");     drawVisualOverlay(app);     ImGui::PopID(); break;
        case 1: ImGui::PushID("debug");       drawVisualDebug(app);       ImGui::PopID(); break;
        default: ImGui::PushID("performance"); drawVisualPerformance(app); ImGui::PopID(); break;
    }
}

// ---------------------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------------------
void drawSetupEngine(App* app)
{
    Settings& s = app->settings;

    beginCard("card_engine");
    {
        cardHeader("engine", icon::Capture, "CAPTURE & ENGINE");

        static const char* captureMethods[] = { "DXGI desktop", "OBS-compatible" };
        int capture = s.captureMethod == "obs" ? 1 : 0;
        if (select("capture_method", &capture, captureMethods, 2))
        {
            s.captureMethod = capture == 1 ? "obs" : "dxgi";
            app->requestPipelineRestart();
        }
        gap(5.0f);

        static const char* engines[] = { "ONNX Runtime", "TensorRT" };
        int engine = s.backend == "tensorrt" ? 1 : 0;
        if (select("engine", &engine, engines, 2))
        {
            s.backend = engine == 1 ? "tensorrt" : "onnx";
            app->requestPipelineRestart();
        }
        gap(5.0f);

        toggleRow("latency", "Latency readout", nullptr, &s.showLatency, pal.accent);
        if (s.showLatency && app->pipeline)
        {
            char cap[16]{}, pre[16]{}, ai[16]{}, post[16]{};
            std::snprintf(cap, sizeof(cap), "%.1f", app->pipeline->captureMs());
            std::snprintf(pre, sizeof(pre), "%.1f", app->pipeline->preprocessMs());
            std::snprintf(ai, sizeof(ai), "%.1f", app->pipeline->inferMs());
            std::snprintf(post, sizeof(post), "%.1f", app->pipeline->postprocessMs());
            const char* labels[] = { "CAP", "PRE", "AI", "POST" };
            const char* values[] = { cap, pre, ai, post };
            telemetryStrip(labels, values, 4);
            mutedText("Milliseconds per stage, latest frame.");
        }
    }
    endCard();
}

void drawSetupModel(App* app)
{
    Settings& s = app->settings;

    beginCard("card_model");
    {
        cardHeader("model", icon::Model, "ACTIVE MODEL");
        const std::filesystem::path activeModel(s.modelPath);
        colorText(pal.accentBright, "%s", activeModel.filename().string().c_str());
        secondaryText("ONNX imports restart only the AI pipeline.");
        gap(5.0f);
        const float half = (ImGui::GetContentRegionAvail().x - 7.0f) * 0.5f;
        if (button("use_default", "USE DEFAULT", ImVec2(half, Metric::buttonHeight)))
            app->useDefaultModel();
        ImGui::SameLine(0.0f, 7.0f);
        if (button("import_onnx", "IMPORT ONNX", ImVec2(-1.0f, Metric::buttonHeight)))
            app->chooseModelFile();
    }
    endCard();
}

void drawSetupInput(App* app)
{
    Settings& s = app->settings;

    beginCard("card_driver");
    {
        const bool ready = app->interceptionReady();

        const ImVec2 start = ImGui::GetCursorScreenPos();
        statusDot(ready ? pal.success : pal.danger, !ready);
        ImGui::SameLine(0.0f, 7.0f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f);
        trackedText("MOUSE DRIVER", FontSize::cardTitle, pal.text, 1.25f);
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 22.0f));

        colorText(ready ? pal.success : pal.danger, "%s", app->interceptionStatus().c_str());
        mutedText("Interception kernel driver  |  INPUT %s",
                  app->input && app->input->isReady() ? "READY" : "OFFLINE");
        gap(5.0f);

        const float half = (ImGui::GetContentRegionAvail().x - 7.0f) * 0.5f;
        if (button("driver_repair", "CHECK / REPAIR", ImVec2(half, 30.0f)))
            app->refreshInterceptionDriver(true); // explicit click: may show one UAC prompt
        ImGui::SameLine(0.0f, 7.0f);
        static std::string testDetail;
        if (button("driver_test", "TEST +50PX", ImVec2(-1.0f, 30.0f)))
        {
            std::string detail;
            app->testInterceptionMove(detail);
            testDetail = detail;
        }
        gap(2.0f);
        mutedText("%s", testDetail.empty() ? "Sends +50px on X through the driver."
                                           : testDetail.c_str());
    }
    endCard();

    gap();

    beginCard("card_display");
    {
        cardHeader("display", icon::Display, "DISPLAY");

        static std::vector<MonitorInfo> monitors;
        static double lastScan = -1e9;
        // Rescan on a timer only. The old code also rescanned whenever the list
        // was empty, which meant enumerating displays every single frame.
        if (nowMs() - lastScan > 1000.0)
        {
            monitors = listMonitors();
            lastScan = nowMs();
        }

        const int monitorCount = static_cast<int>(monitors.size());
        if (monitorCount == 0)
        {
            // Nothing enumerated: never index the vector, just show the state.
            ImGui::BeginDisabled();
            int none = 0;
            static const char* noneItems[] = { "No displays detected" };
            select("monitor_none", &none, noneItems, 1);
            ImGui::EndDisabled();
            gap(4.0f);
            warningText("No displays detected. Capture cannot start until a monitor is available.");
        }
        else
        {
            // A display can disappear between refreshes, so the stored index is
            // re-validated every frame before it is used to index the vector.
            if (s.monitorIndex < 0 || s.monitorIndex >= monitorCount)
                s.monitorIndex = 0;

            const MonitorInfo& current = monitors[static_cast<size_t>(s.monitorIndex)];
            char preview[160]{};
            std::snprintf(preview, sizeof(preview), "%d: %s",
                          s.monitorIndex + 1, current.label.c_str());
            if (beginSelect("monitor", preview))
            {
                for (int i = 0; i < monitorCount; ++i)
                {
                    char item[160]{};
                    std::snprintf(item, sizeof(item), "%d: %s",
                                  i + 1, monitors[static_cast<size_t>(i)].label.c_str());
                    const bool selected = i == s.monitorIndex;
                    ImGui::PushID(i);
                    if (ImGui::Selectable(item, selected))
                    {
                        s.monitorIndex = i;
                        app->requestPipelineRestart();
                    }
                    if (selected)
                        ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
                endSelect();
            }
            gap(4.0f);
            mutedText("Capture centers on this display. Switching restarts the pipeline.");
        }
    }
    endCard();
}

void drawSetupApp(App* app)
{
    Settings& s = app->settings;

    beginCard("card_appearance");
    {
        cardHeader("appearance", icon::Palette, "APPEARANCE");

        static const char* themes[kThemeCount] = {};
        for (int i = 0; i < kThemeCount; ++i)
            themes[i] = themeName(i);
        int theme = std::clamp(s.uiTheme, 0, kThemeCount - 1);
        if (select("theme", &theme, themes, kThemeCount))
        {
            s.uiTheme = theme;
            applyStyle(theme);
        }
        gap(5.0f);
        toggleRow("ui_sounds", "Interface sounds", "Hover tick and click blip on buttons",
                  &s.uiSounds, pal.accent);
        mutedText("Theme is saved with the rest of your configuration.");
    }
    endCard();

    gap();

    beginCard("card_actions");
    {
        cardHeader("config", icon::Save, "CONFIGURATION");
        const float third = (ImGui::GetContentRegionAvail().x - 14.0f) / 3.0f;
        if (button("save", "SAVE", ImVec2(third, 34.0f), ButtonKind::Primary, icon::Save))
            s.save(app->configPath);
        ImGui::SameLine(0.0f, 7.0f);
        if (button("reload", "RELOAD", ImVec2(third, 34.0f), ButtonKind::Secondary, icon::Reload))
        {
            s.load(app->configPath);
            applyStyle(std::clamp(s.uiTheme, 0, kThemeCount - 1));
            app->requestPipelineRestart();
            app->setDebugVisible(s.showScreenCapture);
        }
        ImGui::SameLine(0.0f, 7.0f);
        if (button("exit", "EXIT", ImVec2(-1.0f, 34.0f), ButtonKind::Danger, icon::Exit))
            app->wantExit = true;
        gap(2.0f);
        mutedText("Save writes config.json next to the executable.");
    }
    endCard();
}

void drawSetupPage(App* app)
{
    static int tab = 0;
    static const char* tabs[] = { "ENGINE", "MODEL", "INPUT", "APP" };
    constexpr int kCount = static_cast<int>(std::size(tabs));
    tab = std::clamp(tab, 0, kCount - 1);
    pageChrome("SETUP", "setup_tabs", tabs, kCount, &tab);

    switch (tab)
    {
        case 0: ImGui::PushID("engine"); drawSetupEngine(app); ImGui::PopID(); break;
        case 1: ImGui::PushID("model");  drawSetupModel(app);  ImGui::PopID(); break;
        case 2: ImGui::PushID("input");  drawSetupInput(app);  ImGui::PopID(); break;
        default: ImGui::PushID("app");   drawSetupApp(app);    ImGui::PopID(); break;
    }
}

// ---------------------------------------------------------------------------
// Startup screens
// ---------------------------------------------------------------------------

// Logo + wordmark block shared by the loader and the unlock screen.
void drawBrandBlock(float centerX, float top, float logoRadius, float wordmarkSize)
{
    icon::drawLogo(ImGui::GetWindowDrawList(),
                   ImVec2(ImGui::GetWindowPos().x + centerX, ImGui::GetWindowPos().y + top + logoRadius),
                   logoRadius, pal.accent, pal.accentBright, 1.0f, true);
    const ImVec2 wordmark = trackedTextSize("UNIVERSE", wordmarkSize, 3.0f);
    ImGui::SetCursorPos(ImVec2(centerX - wordmark.x * 0.5f, top + logoRadius * 2.0f + 12.0f));
    trackedText("UNIVERSE", wordmarkSize, pal.text, 3.0f);
}

void drawLoadingScreen(App* app)
{
    const float width = ImGui::GetWindowWidth();
    const float centerX = width * 0.5f;

    drawBrandBlock(centerX, 62.0f, 30.0f, 15.0f);

    const ImVec2 origin = ImGui::GetWindowPos();
    icon::drawSpinner(ImGui::GetWindowDrawList(),
                      ImVec2(origin.x + centerX, origin.y + 190.0f), 11.0f,
                      static_cast<float>(ImGui::GetTime()), pal.accentBright, 2.2f);

    const char* status = "INITIALIZING";
    const ImVec2 size = trackedTextSize(status, FontSize::micro, 1.8f);
    ImGui::SetCursorPos(ImVec2(centerX - size.x * 0.5f, 214.0f));
    trackedText(status, FontSize::micro, pal.textSecondary, 1.8f);

    drawWindowControls(app);
}

void drawUnlockScreen(App* app)
{
    const float width = ImGui::GetWindowWidth();
    const float centerX = width * 0.5f;
    const float fieldWidth = std::min(268.0f, width - 56.0f);
    const float fieldX = centerX - fieldWidth * 0.5f;

    drawBrandBlock(centerX, 52.0f, 30.0f, 15.0f);

    static char license[192]{};
    const KeyAuthClient::State state = app->auth ? app->auth->state() : KeyAuthClient::State::Error;

    ImGui::SetCursorPos(ImVec2(fieldX, 176.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(pal.cardHi));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pal.border));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, 9));
    ImGui::SetNextItemWidth(fieldWidth);
    const bool enterPressed = ImGui::InputTextWithHint(
        "##license", "License key", license, sizeof(license),
        ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    const bool canSubmit = state == KeyAuthClient::State::Ready && license[0] != '\0';
    ImGui::SetCursorPos(ImVec2(fieldX, 220.0f));
    ImGui::BeginDisabled(!canSubmit);
    const bool clicked = button("unlock",
                                state == KeyAuthClient::State::Authenticating ? "CHECKING" : "UNLOCK",
                                ImVec2(fieldWidth, 36.0f),
                                canSubmit ? ButtonKind::Primary : ButtonKind::Secondary);
    ImGui::EndDisabled();
    if ((clicked || enterPressed) && canSubmit)
    {
        if (app->auth->submitLicense(license))
            std::memset(license, 0, sizeof(license));
    }

    const bool error = state == KeyAuthClient::State::Error;
    const ImU32 statusColor = error ? pal.danger
                                    : (state == KeyAuthClient::State::Authenticated ? pal.success
                                                                                    : pal.textSecondary);
    ImGui::SetCursorPos(ImVec2(fieldX, 268.0f));
    ImGui::PushTextWrapPos(fieldX + fieldWidth);
    colorText(statusColor, "%s", app->auth ? app->auth->message().c_str()
                                           : "Authentication is unavailable.");
    ImGui::PopTextWrapPos();

    if (error)
    {
        ImGui::SetCursorPos(ImVec2(fieldX, 316.0f));
        if (button("retry", "RETRY", ImVec2(fieldWidth, 30.0f), ButtonKind::Secondary, icon::Reload))
            app->auth->start();
    }

    ImGui::SetCursorPos(ImVec2(14.0f, ImGui::GetWindowHeight() - 22.0f));
    trackedText("v1.0", FontSize::micro, pal.textMuted, 1.0f);

    drawWindowControls(app);
}

} // namespace

void desiredWindowSize(App* app, int& width, int& height)
{
    if (!app)
        return;
    switch (stageOf(app))
    {
        case Stage::Loading: width = 330; height = 290; break;
        case Stage::Unlock:  width = 390; height = 400; break;
        default:             width = 660; height = 590; break;
    }
}

void draw(App* app)
{
    if (!app)
        return;

    // Apply the palette before any backgrounds are submitted. Theme changes
    // made inside the Setup page otherwise left the already-drawn page on the
    // previous palette until a later frame on some drivers.
    static int appliedTheme = -1;
    const int requestedTheme = std::clamp(app->settings.uiTheme, 0, kThemeCount - 1);
    if (appliedTheme != requestedTheme)
    {
        applyStyle(requestedTheme);
        appliedTheme = requestedTheme;
    }
    setSoundsEnabled(app->settings.uiSounds);

    static int page = 0;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##universe_overlay", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);

    const Stage stage = stageOf(app);
    if (stage == Stage::Main)
    {
        drawMainBackdrop();
        drawTitleBar(app);
        page = drawSidebar(page);

        const float pageWidth = ImGui::GetWindowWidth() - kSidebarWidth - kPagePadding * 2.0f;
        const float pageHeight = ImGui::GetWindowHeight() - kTitleBarHeight - kFooterHeight - 12.0f;
        ImGui::SetCursorPos(ImVec2(kSidebarWidth + kPagePadding, kTitleBarHeight + 10.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild("##page", ImVec2(pageWidth, pageHeight),
                          ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        // One scope per page keeps controls unique even when two pages reuse
        // the same component ids.
        if (page == 0)      { ImGui::PushID("page_aim");    drawAimPage(app);    ImGui::PopID(); }
        else if (page == 1) { ImGui::PushID("page_visual"); drawVisualPage(app); ImGui::PopID(); }
        else                { ImGui::PushID("page_setup");  drawSetupPage(app);  ImGui::PopID(); }
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::EndChild();
        ImGui::PopStyleVar();

        drawFooter();
    }
    else
    {
        drawSpaceBackdrop();
        if (stage == Stage::Loading)
        {
            ImGui::PushID("loading");
            drawLoadingScreen(app);
            ImGui::PopID();
        }
        else
        {
            ImGui::PushID("unlock");
            drawUnlockScreen(app);
            ImGui::PopID();
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace ui
} // namespace ua

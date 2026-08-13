#include "gui/ui.h"

#include "gui/app.h"
#include "auth/keyauth_client.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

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

ImU32 kBg = IM_COL32(238, 243, 251, 255);
ImU32 kPanel = IM_COL32(255, 255, 255, 255);
ImU32 kPanelHover = IM_COL32(244, 242, 250, 255);
ImU32 kBorder = IM_COL32(218, 220, 230, 255);
ImU32 kText = IM_COL32(30, 33, 44, 255);
ImU32 kMuted = IM_COL32(108, 115, 134, 255);
ImU32 kCyan = IM_COL32(120, 91, 173, 255);
ImU32 kBlue = IM_COL32(75, 126, 188, 255);
ImU32 kGreen = IM_COL32(41, 151, 124, 255);
ImU32 kRed = IM_COL32(210, 71, 105, 255);
ImU32 kAmber = IM_COL32(176, 119, 31, 255);
ImU32 kButtonBg = IM_COL32(248, 248, 251, 255);
ImU32 kSelected = IM_COL32(232, 222, 247, 255);

float approach(float current, float target, float speed)
{
    const float t = 1.0f - std::exp(-ImGui::GetIO().DeltaTime * speed);
    return current + (target - current) * t;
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

void label(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

void sectionTitle(const char* title, const char* detail = nullptr)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kText));
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    if (detail)
    {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextWrapped("%s", detail);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
}

bool toggle(const char* id, bool* value, ImU32 active = kGreen)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(38.0f, 21.0f);
    ImGui::InvisibleButton(id, size);
    const bool clicked = ImGui::IsItemClicked();
    if (clicked) *value = !*value;

    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID animId = ImGui::GetID((std::string(id) + "##anim").c_str());
    float t = storage->GetFloat(animId, *value ? 1.0f : 0.0f);
    t = approach(t, *value ? 1.0f : 0.0f, 18.0f);
    storage->SetFloat(animId, t);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 off = ImGui::GetColorU32(ImVec4(0.84f, 0.85f, 0.89f, 1.0f));
    const ImVec4 off4 = ImGui::ColorConvertU32ToFloat4(off);
    const ImVec4 on4 = ImGui::ColorConvertU32ToFloat4(active);
    const ImVec4 mixed(off4.x + (on4.x - off4.x) * t,
                       off4.y + (on4.y - off4.y) * t,
                       off4.z + (on4.z - off4.z) * t,
                       off4.w + (on4.w - off4.w) * t);
    const ImU32 bg = ImGui::GetColorU32(mixed);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), bg, size.y * 0.5f);
    const float knobX = pos.x + 3.0f + t * 17.0f;
    dl->AddCircleFilled(ImVec2(knobX + 7.5f, pos.y + 10.5f), 7.5f,
                        IM_COL32(255, 255, 255, 255));
    return clicked;
}

bool toggleRow(const char* title, const char* hint, const char* id, bool* value, ImU32 active = kGreen)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const float textWidth = std::max(80.0f, available - 52.0f);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(start.x + textWidth);
    sectionTitle(title);
    if (hint)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::TextWrapped("%s", hint);
        ImGui::PopStyleColor();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float textBottom = ImGui::GetItemRectMax().y;
    ImGui::SetCursorScreenPos(ImVec2(start.x + available - 38.0f,
                                     start.y + (hint ? 6.0f : 0.0f)));
    const bool changed = toggle(id, value, active);
    const float bottom = std::max(textBottom, start.y + 27.0f);
    ImGui::SetCursorScreenPos(ImVec2(start.x, bottom));
    ImGui::Dummy(ImVec2(available, 1.0f));
    return changed;
}

void cardBegin(const char* id, float height)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(kPanel));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(kBorder));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(13, 12));
    // NoScrollWithMouse forwards wheel input to the parent page. Do not pair
    // it with NoScrollbar: Dear ImGui explicitly disables forwarding when
    // both flags are present.
    ImGui::BeginChild(id, ImVec2(0, height), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollWithMouse);
}

void cardEnd()
{
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

void sliderHelp(const char* help)
{
    if (!help) return;
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextUnformatted("[i]");
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f, 0.0f), ImVec2(310.0f, 1000.0f));
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 280.0f);
        ImGui::TextWrapped("%s", help);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

bool sliderIntRow(const char* title, const char* id, int* value, int low, int high,
                  const char* format, const char* help)
{
    (void)format;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    constexpr float titleWidth = 140.0f;
    constexpr float numberWidth = 70.0f;
    sectionTitle(title);
    sliderHelp(help);
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(ImVec2(start.x + titleWidth, start.y));
    ImGui::SetNextItemWidth(std::max(45.0f, available - titleWidth - numberWidth - 10.0f));
    bool changed = ImGui::SliderInt("##slider", value, low, high, "", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetCursorScreenPos(ImVec2(start.x + available - numberWidth, start.y));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kCyan));
    ImGui::SetNextItemWidth(numberWidth);
    const bool typed = ImGui::InputInt("##number", value, 0, 0,
                                       ImGuiInputTextFlags_CharsDecimal);
    if (typed)
        *value = std::clamp(*value, low, high);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click, Ctrl+A, then type a value (%d to %d)", low, high);
    ImGui::PopStyleColor();
    changed |= typed;
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 30.0f));
    ImGui::Dummy(ImVec2(available, 1.0f));
    return changed;
}

bool sliderFloatRow(const char* title, const char* id, float* value, float low, float high,
                    const char* help)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    constexpr float titleWidth = 140.0f;
    constexpr float numberWidth = 70.0f;
    sectionTitle(title);
    sliderHelp(help);
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(ImVec2(start.x + titleWidth, start.y));
    ImGui::SetNextItemWidth(std::max(45.0f, available - titleWidth - numberWidth - 10.0f));
    bool changed = ImGui::SliderFloat("##slider", value, low, high, "", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetCursorScreenPos(ImVec2(start.x + available - numberWidth, start.y));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kCyan));
    ImGui::SetNextItemWidth(numberWidth);
    const bool typed = ImGui::InputFloat("##number", value, 0.0f, 0.0f, "%.2f",
                                         ImGuiInputTextFlags_CharsDecimal |
                                         ImGuiInputTextFlags_CharsScientific);
    if (typed)
        *value = std::clamp(*value, low, high);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click, Ctrl+A, then type a value (%.2f to %.2f)", low, high);
    ImGui::PopStyleColor();
    changed |= typed;
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 30.0f));
    ImGui::Dummy(ImVec2(available, 1.0f));
    return changed;
}

void drawHeader(App* app)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    dl->AddRectFilled(wp, ImVec2(wp.x + ImGui::GetWindowWidth(), wp.y + 56.0f),
                      kPanel);
    dl->AddLine(ImVec2(wp.x, wp.y + 56.0f),
                ImVec2(wp.x + ImGui::GetWindowWidth(), wp.y + 56.0f), kBorder);

    ImGui::SetCursorPos(ImVec2(14, 13));
    const ImVec2 logo = ImGui::GetCursorScreenPos();
    dl->AddCircleFilled(ImVec2(logo.x + 15, logo.y + 15), 15, kCyan);
    dl->AddCircleFilled(ImVec2(logo.x + 15, logo.y + 15), 7, kPanel);
    ImGui::Dummy(ImVec2(36, 30));
    ImGui::SameLine();
    ImGui::SetCursorPosY(11);
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kText));
    ImGui::TextUnformatted("UNIVERSE");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextUnformatted("VISION ASSIST");
    ImGui::PopStyleColor();
    ImGui::EndGroup();

    ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 102.0f, 14.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kPanelHover));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(kBorder));
    if (ImGui::Button("_", ImVec2(38, 28)))
        app->setPanelVisible(false);
    ImGui::SameLine(0, 4);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kRed));
    if (ImGui::Button("X", ImVec2(38, 28)))
        app->wantExit = true;
    ImGui::PopStyleColor(4);
}

int drawNavigation(int page)
{
    static const char* names[] = { "AIM", "VISUAL", "SETUP" };
    ImGui::SetCursorPos(ImVec2(12, 66));
    const float width = (ImGui::GetWindowWidth() - 24.0f - 8.0f) / 3.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    for (int i = 0; i < 3; ++i)
    {
        if (i) ImGui::SameLine(0, 4);
        ImGui::PushStyleColor(ImGuiCol_Button, i == page
            ? ImGui::ColorConvertU32ToFloat4(kSelected)
            : ImGui::ColorConvertU32ToFloat4(kButtonBg));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kPanelHover));
        ImGui::PushStyleColor(ImGuiCol_Text, i == page
            ? ImGui::ColorConvertU32ToFloat4(kCyan)
            : ImGui::ColorConvertU32ToFloat4(kMuted));
        if (ImGui::Button(names[i], ImVec2(width, 34))) page = i;
        ImGui::PopStyleColor(3);
    }
    ImGui::PopStyleVar();
    return page;
}

void drawAuthGate(App* app)
{
    drawHeader(app);

    ImGui::SetCursorPos(ImVec2(12.0f, 78.0f));
    cardBegin("##license_gate", 312.0f);
    ImGui::Dummy(ImVec2(0.0f, 8.0f));

    const float centerX = ImGui::GetWindowWidth() * 0.5f;
    const ImVec2 badge = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(badge.x + centerX - 13.0f, badge.y + 19.0f), 19.0f,
        kSelected);
    ImGui::GetWindowDrawList()->AddCircleFilled(
        ImVec2(badge.x + centerX - 13.0f, badge.y + 19.0f), 8.0f, kCyan);
    ImGui::Dummy(ImVec2(0.0f, 47.0f));

    const char* title = "LICENSE ACCESS";
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(title).x) * 0.5f);
    sectionTitle(title);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Enter your UniverseAi license. Verification runs securely without blocking the interface.");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, 8.0f));

    static char license[192]{};
    ImGui::SetNextItemWidth(-1.0f);
    const bool enterPressed = ImGui::InputTextWithHint(
        "##license", "License key", license, sizeof(license),
        ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);

    const KeyAuthClient::State state = app->auth
        ? app->auth->state() : KeyAuthClient::State::Error;
    const bool canSubmit = state == KeyAuthClient::State::Ready && license[0] != '\0';
    ImGui::BeginDisabled(!canSubmit);
    if ((ImGui::Button(state == KeyAuthClient::State::Authenticating
                           ? "CHECKING..." : "UNLOCK UNIVERSEAI",
                       ImVec2(-1.0f, 34.0f)) || enterPressed) && canSubmit)
    {
        if (app->auth->submitLicense(license))
            std::memset(license, 0, sizeof(license));
    }
    ImGui::EndDisabled();

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    const bool error = state == KeyAuthClient::State::Error;
    ImGui::PushStyleColor(ImGuiCol_Text,
        ImGui::ColorConvertU32ToFloat4(error ? kRed :
            (state == KeyAuthClient::State::Authenticated ? kGreen : kMuted)));
    const std::string status = app->auth ? app->auth->message() : "Authentication is unavailable.";
    ImGui::TextWrapped("%s", status.c_str());
    ImGui::PopStyleColor();

    if (error)
    {
        if (ImGui::Button("RETRY CONNECTION", ImVec2(-1.0f, 30.0f)))
            app->auth->start();
    }
    cardEnd();

    ImGui::SetCursorPos(ImVec2(14.0f, ImGui::GetWindowHeight() - 21.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextUnformatted("KEYAUTH  SECURE LICENSE");
    ImGui::SameLine(ImGui::GetWindowWidth() - 100.0f);
    ImGui::TextUnformatted("v1.0");
    ImGui::PopStyleColor();
}

void drawTrackingPage(App* app)
{
    Settings& s = app->settings;
    const bool running = app->pipeline && app->pipeline->running();
    const int locked = app->pipeline ? app->pipeline->lockedTarget() : -1;
    const bool ready = running && s.trackingEnabled && app->input && app->input->isReady();
    const bool live = ready && app->pipeline->aim().activationActive();
    const bool armed = ready && s.holdToActivate && !live;

    ImGui::BeginTable("##aim_columns", 2,
                      ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV);
    ImGui::TableNextColumn();

    cardBegin("##tracking_master", 116);
    sectionTitle(live ? "AIM ASSIST ACTIVE" : (armed ? "AIM ASSIST READY" : "AIM ASSIST OFF"));
    ImGui::SameLine(ImGui::GetWindowWidth() - 58.0f);
    toggle("##tracking", &s.trackingEnabled);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextUnformatted("F2 toggles aim assist globally");
    ImGui::Text("TARGET %s   |   INPUT %s", locked >= 0 ? "LOCKED" : "NONE",
                app->input && app->input->isReady() ? "READY" : "OFFLINE");
    ImGui::Text("MODEL %s   |   %d PX FOV",
                app->pipeline->engineReady() ? "LOADED" : "ERROR", s.fovSize);
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##tracking_activation", 150);
    sectionTitle("AIM ASSIST MODE", "continuous or hold activation");
    const float modeWidth = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
    ImGui::PushStyleColor(ImGuiCol_Button, !s.holdToActivate
        ? ImGui::ColorConvertU32ToFloat4(kSelected)
        : ImGui::ColorConvertU32ToFloat4(kButtonBg));
    if (ImGui::Button("AUTO", ImVec2(modeWidth, 30))) s.holdToActivate = false;
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 6);
    ImGui::PushStyleColor(ImGuiCol_Button, s.holdToActivate
        ? ImGui::ColorConvertU32ToFloat4(kSelected)
        : ImGui::ColorConvertU32ToFloat4(kButtonBg));
    if (ImGui::Button("HOLD", ImVec2(-1, 30))) s.holdToActivate = true;
    ImGui::PopStyleColor();

    static bool waitingForKey = false;
    static bool waitingForRelease = false;
    if (s.holdToActivate)
    {
        const std::string bindLabel = waitingForKey ? "PRESS A KEY OR MOUSE BUTTON..." : ("BIND  " + keyName(s.holdVirtualKey));
        if (ImGui::Button(bindLabel.c_str(), ImVec2(-1, 30)))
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
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::TextWrapped("Auto confirms a target across 2 fresh frames.");
        ImGui::PopStyleColor();
    }
    cardEnd();

    ImGui::Spacing();
    cardBegin("##trigger", 166);
    toggleRow("TRIGGER", "Shoots when a detection covers the crosshair", "##trigger_enabled",
              &s.triggerEnabled, kRed);
    sliderIntRow("Shot delay", "##trigger_delay", &s.triggerDelayMs, 0, 250, "%d ms",
                 "Delay before and between shots. Move left for faster firing; move right for a more deliberate response.");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Off by default. Clicking is blocked while this menu is focused.");
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##tracking_tune", 444);
    if (sliderIntRow("FOV capture", "##fov", &s.fovSize, 160, 640, "%d px",
                     "Drag right for a larger capture/search area. Drag left for a smaller area with less preprocessing work."))
        app->updateFovSize(s.fovSize);
    ImGui::Spacing();
    sliderIntRow("Response speed", "##speed", &s.trackingSpeed, 1, 300, "%d%%",
                 "Drag right for a faster response and larger movement per frame. Drag left for slower, more controlled movement. The extended range reaches 300%. ");
    ImGui::Spacing();
    sliderIntRow("Target damp", "##damp", &s.trackingDamp, 0, 200, "%d%%",
                 "Drag right for stronger braking near the target and less overshoot. Drag left for less braking and a more immediate response.");
    ImGui::Spacing();
    sliderIntRow("AI confidence", "##confidence", &s.confidenceThreshold, 10, 99, "%d%%",
                 "Drag right: stricter, fewer false targets. Drag left: more sensitive, but may accept noise.");
    ImGui::Spacing();
    sectionTitle("Aim zone");
    sliderHelp("Choose the base location inside the detected box: Head is highest, Chest is upper-middle, and Body is near the center.");
    ImGui::Spacing();
    static const char* zones[] = { "HEAD", "CHEST", "BODY" };
    const float zoneWidth = (ImGui::GetContentRegionAvail().x - 12.0f) / 3.0f;
    for (int zone = 0; zone < 3; ++zone)
    {
        if (zone) ImGui::SameLine(0, 6);
        ImGui::PushStyleColor(ImGuiCol_Button, s.aimZone == zone
            ? ImGui::ColorConvertU32ToFloat4(kSelected)
            : ImGui::ColorConvertU32ToFloat4(kButtonBg));
        if (ImGui::Button(zones[zone], ImVec2(zoneWidth, 28))) s.aimZone = zone;
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    sliderIntRow("Horizontal offset", "##aim_offset_x", &s.aimOffsetX, -150, 150, "%+d px",
                 "Drag right to move the actual aim point right. Drag left to move it left. This is a direct pixel offset.");
    ImGui::Spacing();
    sliderIntRow("Vertical offset", "##aim_offset_y", &s.aimOffsetY, -150, 150, "%+d px",
                 "Drag right to move the actual aim point down. Drag left to move it up. This is a direct pixel offset.");
    cardEnd();
    ImGui::EndTable();
}

void drawVisualPage(App* app)
{
    Settings& s = app->settings;
    ImGui::BeginTable("##visual_columns", 2,
                      ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV);
    ImGui::TableNextColumn();
    cardBegin("##debug_capture", 104);
    bool debugVisible = s.showScreenCapture;
    if (toggleRow("FOV debug window", "Opens a separate square capture preview", "##debug_window", &debugVisible, kCyan))
        app->setDebugVisible(debugVisible);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::Text("Preview size: %d x %d px  |  disabled on first launch", s.fovSize, s.fovSize);
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##visual_style", 112);
    sliderFloatRow("Overlay opacity", "##opacity", &s.overlayOpacity, 0.10f, 1.0f,
                   "Drag right: make FOV and target visuals more opaque. Drag left: make them more transparent.");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Visual opacity updates live on both overlay windows.");
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##overlay_options", 245);
    sectionTitle("ON-SCREEN VISUALS", "click-through game overlay");
    ImGui::Spacing();
    toggleRow("Debug annotations", "Apply the same layers to the FOV debug window", "##debug_overlay", &s.showDebugOverlay, kCyan);
    toggleRow("Target boxes", nullptr, "##boxes", &s.showTargetBoxes, kBlue);
    toggleRow("Locked tracer", nullptr, "##tracer", &s.showTracerLines, kAmber);
    toggleRow("Show FOV circle", nullptr, "##ring", &s.showFovRing, kCyan);
    toggleRow("Crosshair", nullptr, "##crosshair", &s.showCrosshair, kCyan);
    toggleRow("Head marker", nullptr, "##head", &s.showHeadDot, kRed);
    cardEnd();
    ImGui::EndTable();
}

void drawSetupPage(App* app)
{
    Settings& s = app->settings;
    ImGui::BeginTable("##setup_columns", 2,
                      ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV);
    ImGui::TableNextColumn();

    cardBegin("##engine_setup", 174);
    sectionTitle("CAPTURE & ENGINE");
    ImGui::Spacing();
    static const char* captureMethods[] = { "DXGI desktop", "OBS-compatible" };
    int capture = s.captureMethod == "obs" ? 1 : 0;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##capture_method", &capture, captureMethods, 2))
    {
        s.captureMethod = capture == 1 ? "obs" : "dxgi";
        app->requestPipelineRestart();
    }
    static const char* engines[] = { "ONNX Runtime", "TensorRT" };
    int engine = s.backend == "tensorrt" ? 1 : 0;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##engine", &engine, engines, 2))
    {
        s.backend = engine == 1 ? "tensorrt" : "onnx";
        app->requestPipelineRestart();
    }
    toggleRow("Latency readout", nullptr, "##latency", &s.showLatency, kBlue);
    if (s.showLatency && app->pipeline)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::Text("CAP %.1f  PRE %.1f  AI %.1f  POST %.1f ms",
                    app->pipeline->captureMs(), app->pipeline->preprocessMs(),
                    app->pipeline->inferMs(), app->pipeline->postprocessMs());
        ImGui::PopStyleColor();
    }
    cardEnd();

    ImGui::Spacing();
    cardBegin("##model_setup", 158);
    sectionTitle("ACTIVE MODEL", "ONNX imports restart only the AI pipeline");
    ImGui::Spacing();
    const std::filesystem::path activeModel(s.modelPath);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kCyan));
    ImGui::TextWrapped("%s", activeModel.filename().string().c_str());
    ImGui::PopStyleColor();
    const float modelButtonWidth = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
    if (ImGui::Button("USE DEFAULT", ImVec2(modelButtonWidth, 31)))
        app->useDefaultModel();
    ImGui::SameLine(0, 6);
    if (ImGui::Button("IMPORT ONNX", ImVec2(-1, 31)))
        app->chooseModelFile();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##target_setup", 138);
    sectionTitle("TARGET WINDOW", "blank uses display center");
    ImGui::Spacing();
    static char titleBuffer[256]{};
    static std::string previousTitle;
    if (previousTitle != s.targetWindowTitle)
    {
        std::snprintf(titleBuffer, sizeof(titleBuffer), "%s", s.targetWindowTitle.c_str());
        previousTitle = s.targetWindowTitle;
    }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##target_title", "Exact game window title (optional)",
                                 titleBuffer, sizeof(titleBuffer)))
    {
        s.targetWindowTitle = titleBuffer;
        previousTitle = s.targetWindowTitle;
    }
    if (ImGui::Button("APPLY TARGET", ImVec2(-1, 30)))
        app->requestPipelineRestart();
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##performance_setup", 310);
    sectionTitle("PERFORMANCE", "live controls - no restart required");
    ImGui::Spacing();
    toggleRow("VSync", "Sync menu/debug presentation to the monitor refresh", "##vsync", &s.vsync, kBlue);
    bool streamProof = s.streamProof;
    if (toggleRow("Stream proof", "Hide UI, debug preview and FOV visuals from screen capture", "##stream_proof", &streamProof, kCyan))
        app->setStreamProof(streamProof);
    toggleRow("Fresh-frame limit", "Software cap for captured frames; VSync is separate", "##max_fps_toggle", &s.maxFpsEnabled, kCyan);
    toggleRow("Fast AI resize", "Maximum throughput; turn off for smoother bilinear model input", "##fast_resize", &s.fastPreprocess, kGreen);
    if (s.maxFpsEnabled)
    {
        sliderIntRow("Max AI FPS", "##max_ai_fps", &s.fpsCap, 30, 1000, "%d",
                     "Drag right: allow more frames per second and more CPU/GPU use. Drag left: reduce load and power use.");
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kAmber));
        ImGui::TextUnformatted("NO SOFTWARE CAP - display/game source can still be the limit");
        ImGui::PopStyleColor();
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::Text("SCREEN %.0f   |   AI %.0f   |   CAPACITY %.0f FPS",
                app->pipeline->captureFps(), app->pipeline->inferenceFps(),
                app->pipeline->processingCapacityFps());
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##appearance_setup", 112);
    sectionTitle("APPEARANCE", "switches instantly");
    ImGui::Spacing();
    static const char* themes[] = { "Arctic Light", "Midnight", "Graphite", "Lavender" };
    int theme = std::clamp(s.uiTheme, 0, 3);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::Combo("##theme", &theme, themes, 4))
    {
        s.uiTheme = theme;
        applyStyle(theme);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Theme is saved with the rest of your configuration.");
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##config_actions", 88);
    const float actionWidth = (ImGui::GetContentRegionAvail().x - 12.0f) / 3.0f;
    if (ImGui::Button("SAVE", ImVec2(actionWidth, 32))) s.save(app->configPath);
    ImGui::SameLine(0, 6);
    if (ImGui::Button("RELOAD", ImVec2(actionWidth, 32)))
    {
        s.load(app->configPath);
        applyStyle(s.uiTheme);
        app->requestPipelineRestart();
        app->setDebugVisible(s.showScreenCapture);
    }
    ImGui::SameLine(0, 6);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kRed));
    if (ImGui::Button("EXIT", ImVec2(-1, 30))) app->wantExit = true;
    ImGui::PopStyleColor();
    cardEnd();
    ImGui::EndTable();
}

} // namespace

void applyStyle(int theme)
{
    switch (std::clamp(theme, 0, 3))
    {
        case 1: // Midnight
            kBg = IM_COL32(13, 16, 25, 255); kPanel = IM_COL32(22, 26, 38, 255);
            kPanelHover = IM_COL32(39, 42, 59, 255); kBorder = IM_COL32(54, 59, 78, 255);
            kText = IM_COL32(239, 241, 249, 255); kMuted = IM_COL32(151, 157, 180, 255);
            kCyan = IM_COL32(163, 112, 255, 255); kBlue = IM_COL32(99, 164, 255, 255);
            kGreen = IM_COL32(64, 211, 165, 255); kRed = IM_COL32(255, 102, 139, 255);
            kAmber = IM_COL32(240, 178, 78, 255); kButtonBg = IM_COL32(29, 33, 47, 255);
            kSelected = IM_COL32(68, 47, 98, 255); break;
        case 2: // Graphite
            kBg = IM_COL32(25, 27, 30, 255); kPanel = IM_COL32(35, 38, 42, 255);
            kPanelHover = IM_COL32(48, 52, 57, 255); kBorder = IM_COL32(66, 71, 77, 255);
            kText = IM_COL32(240, 242, 243, 255); kMuted = IM_COL32(158, 164, 170, 255);
            kCyan = IM_COL32(106, 207, 193, 255); kBlue = IM_COL32(104, 165, 232, 255);
            kGreen = IM_COL32(86, 202, 145, 255); kRed = IM_COL32(238, 105, 122, 255);
            kAmber = IM_COL32(226, 174, 80, 255); kButtonBg = IM_COL32(42, 45, 50, 255);
            kSelected = IM_COL32(42, 80, 77, 255); break;
        case 3: // Lavender
            kBg = IM_COL32(31, 25, 43, 255); kPanel = IM_COL32(44, 35, 59, 255);
            kPanelHover = IM_COL32(61, 48, 81, 255); kBorder = IM_COL32(81, 67, 102, 255);
            kText = IM_COL32(247, 240, 255, 255); kMuted = IM_COL32(182, 166, 201, 255);
            kCyan = IM_COL32(190, 132, 255, 255); kBlue = IM_COL32(128, 169, 255, 255);
            kGreen = IM_COL32(83, 218, 169, 255); kRed = IM_COL32(255, 112, 154, 255);
            kAmber = IM_COL32(242, 185, 91, 255); kButtonBg = IM_COL32(52, 41, 69, 255);
            kSelected = IM_COL32(84, 55, 117, 255); break;
        default: // Arctic light
            kBg = IM_COL32(238, 243, 251, 255); kPanel = IM_COL32(255, 255, 255, 255);
            kPanelHover = IM_COL32(244, 242, 250, 255); kBorder = IM_COL32(218, 220, 230, 255);
            kText = IM_COL32(30, 33, 44, 255); kMuted = IM_COL32(108, 115, 134, 255);
            kCyan = IM_COL32(120, 91, 173, 255); kBlue = IM_COL32(75, 126, 188, 255);
            kGreen = IM_COL32(41, 151, 124, 255); kRed = IM_COL32(210, 71, 105, 255);
            kAmber = IM_COL32(176, 119, 31, 255); kButtonBg = IM_COL32(248, 248, 251, 255);
            kSelected = IM_COL32(232, 222, 247, 255); break;
    }

    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 12.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 7.0f;
    s.GrabRounding = 8.0f;
    s.PopupRounding = 9.0f;
    s.WindowBorderSize = 0.0f;
    s.FrameBorderSize = 1.0f;
    s.WindowPadding = ImVec2(12, 12);
    s.FramePadding = ImVec2(9, 6);
    s.ItemSpacing = ImVec2(8, 6);
    s.ScrollbarSize = 7.0f;
    s.GrabMinSize = 12.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(kText);
    c[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(kMuted);
    c[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(kBg);
    c[ImGuiCol_ChildBg] = ImGui::ColorConvertU32ToFloat4(kPanel);
    c[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(kPanel);
    c[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(kBorder);
    c[ImGuiCol_FrameBg] = ImGui::ColorConvertU32ToFloat4(kButtonBg);
    c[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(kPanelHover);
    c[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(kSelected);
    c[ImGuiCol_Button] = ImGui::ColorConvertU32ToFloat4(kButtonBg);
    c[ImGuiCol_ButtonHovered] = ImGui::ColorConvertU32ToFloat4(kPanelHover);
    c[ImGuiCol_ButtonActive] = ImGui::ColorConvertU32ToFloat4(kSelected);
    c[ImGuiCol_CheckMark] = ImGui::ColorConvertU32ToFloat4(kCyan);
    c[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(kCyan);
    c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(kGreen);
    c[ImGuiCol_Header] = ImGui::ColorConvertU32ToFloat4(kSelected);
    c[ImGuiCol_HeaderHovered] = ImGui::ColorConvertU32ToFloat4(kPanelHover);
    c[ImGuiCol_HeaderActive] = ImGui::ColorConvertU32ToFloat4(kSelected);
    c[ImGuiCol_ScrollbarBg] = ImGui::ColorConvertU32ToFloat4(kBg);
    c[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(kBorder);
    c[ImGuiCol_ScrollbarGrabHovered] = ImGui::ColorConvertU32ToFloat4(kMuted);
    c[ImGuiCol_ScrollbarGrabActive] = ImGui::ColorConvertU32ToFloat4(kCyan);
    c[ImGuiCol_Separator] = ImGui::ColorConvertU32ToFloat4(kBorder);
    ImVec4 selected = ImGui::ColorConvertU32ToFloat4(kSelected);
    selected.w = 0.75f;
    c[ImGuiCol_TextSelectedBg] = selected;
}

void draw(App* app)
{
    if (!app)
        return;

    // Apply the palette before any backgrounds are submitted. Theme changes
    // made inside the Setup page otherwise left the already-drawn page white
    // until a later frame on some drivers.
    static int appliedTheme = -1;
    const int requestedTheme = std::clamp(app->settings.uiTheme, 0, 3);
    if (appliedTheme != requestedTheme)
    {
        applyStyle(requestedTheme);
        appliedTheme = requestedTheme;
    }

    static int page = 0;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##universe_overlay", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);

    const ImVec2 bgPos = ImGui::GetWindowPos();
    const ImVec2 bgEnd(bgPos.x + ImGui::GetWindowWidth(), bgPos.y + ImGui::GetWindowHeight());
    ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
        bgPos, bgEnd,
        kPanel, kBg, kBg, kPanel);

    if (!app->auth || !app->auth->authenticated())
    {
        drawAuthGate(app);
    }
    else
    {
        drawHeader(app);
        page = drawNavigation(page);

        ImGui::SetCursorPos(ImVec2(12, 108));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(kBg));
        ImGui::BeginChild("##page", ImVec2(ImGui::GetWindowWidth() - 24, ImGui::GetWindowHeight() - 136),
                          ImGuiChildFlags_None, 0);
        if (page == 0) drawTrackingPage(app);
        else if (page == 1) drawVisualPage(app);
        else drawSetupPage(app);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImGui::SetCursorPos(ImVec2(14, ImGui::GetWindowHeight() - 21));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::TextUnformatted("INSERT  SHOW / HIDE");
        ImGui::SameLine(ImGui::GetWindowWidth() - 100);
        ImGui::TextUnformatted("v1.0");
        ImGui::PopStyleColor();
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace ui
} // namespace ua

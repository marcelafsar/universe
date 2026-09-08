#include "gui/ui.h"

#include "gui/app.h"
#include "gui/sound_fx.h"
#include "auth/keyauth_client.h"
#include "capture/game_capture.h"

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

// 0..1 breathing cycle for live indicators.
float pulse01(float speed = 3.0f)
{
    return 0.5f + 0.5f * std::sin(static_cast<float>(nowMs()) / 1000.0f * speed);
}

// Small status dot drawn at the cursor with an optional breathing glow.
void statusDot(ImU32 color, bool breathing)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c = ImGui::GetCursorScreenPos();
    const ImVec2 center(c.x + 5.0f, c.y + 7.0f);
    if (breathing)
    {
        const float p = pulse01();
        const ImVec4 base = ImGui::ColorConvertU32ToFloat4(color);
        dl->AddCircleFilled(center, 5.0f + p * 3.0f,
                            ImGui::GetColorU32(ImVec4(base.x, base.y, base.z, 0.18f + 0.12f * p)));
    }
    dl->AddCircleFilled(center, 5.0f, color);
    ImGui::Dummy(ImVec2(14.0f, 14.0f));
}

// Drop-in ImGui::Button with hover tick + click blip (when enabled).
bool sButton(const char* label, const ImVec2& size, bool sounds)
{
    const bool pressed = ImGui::Button(label, size);
    if (!sounds)
        return pressed;
    if (pressed)
        SoundFX::click();
    else if (ImGui::IsItemHovered())
    {
        static ImGuiID lastHover = 0;
        const ImGuiID id = ImGui::GetItemID();
        if (id != lastHover)
        {
            lastHover = id;
            SoundFX::hover();
        }
    }
    return pressed;
}

// Foldable section header: full-width "+/- TITLE" button. Returns open state.
bool folder(const char* id, bool* open, const char* title, bool sounds)
{
    ImGui::PushID(id);
    char label[128]{};
    std::snprintf(label, sizeof(label), "%s   %s", *open ? "-" : "+", title);
    if (sButton(label, ImVec2(-1, 26), sounds))
        *open = !*open;
    ImGui::PopID();
    return *open;
}
bool colorRow(const char* id, const char* title, uint32_t* argb)
{
    float rgb[3] = {
        static_cast<float>((*argb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((*argb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(*argb & 0xFF) / 255.0f,
    };
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kText));
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(start.x + available - 170.0f, start.y));
    ImGui::SetNextItemWidth(170.0f);
    const bool changed = ImGui::ColorEdit3(id, rgb, ImGuiColorEditFlags_NoInputs);
    if (changed)
    {
        const auto ch = [](float v) {
            return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
        };
        *argb = 0xFF000000u | (ch(rgb[0]) << 16) | (ch(rgb[1]) << 8) | ch(rgb[2]);
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 28.0f));
    ImGui::Dummy(ImVec2(available, 1.0f));
    return changed;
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

int drawNavigation(int page, bool sounds)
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
        if (sButton(names[i], ImVec2(width, 34), sounds)) page = i;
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
    if ((sButton(state == KeyAuthClient::State::Authenticating
                     ? "CHECKING..." : "UNLOCK UNIVERSEAI",
                 ImVec2(-1.0f, 34.0f), app->settings.uiSounds) || enterPressed) && canSubmit)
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
        if (sButton("RETRY CONNECTION", ImVec2(-1.0f, 30.0f), app->settings.uiSounds))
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

    ImGui::BeginTable("##aim_columns", 2, ImGuiTableFlags_SizingStretchSame);
    ImGui::TableNextColumn();

    cardBegin("##tracking_master", 116);
    statusDot(live ? kGreen : (armed ? kAmber : kMuted), live);
    ImGui::SameLine();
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
    cardBegin("##tracking_activation", 196);
    sectionTitle("AIM ASSIST MODE", "continuous or hold activation");
    const float modeWidth = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
    ImGui::PushStyleColor(ImGuiCol_Button, !s.holdToActivate
        ? ImGui::ColorConvertU32ToFloat4(kSelected)
        : ImGui::ColorConvertU32ToFloat4(kButtonBg));
    if (sButton("AUTO", ImVec2(modeWidth, 30), app->settings.uiSounds)) s.holdToActivate = false;
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 6);
    ImGui::PushStyleColor(ImGuiCol_Button, s.holdToActivate
        ? ImGui::ColorConvertU32ToFloat4(kSelected)
        : ImGui::ColorConvertU32ToFloat4(kButtonBg));
    if (sButton("HOLD", ImVec2(-1, 30), app->settings.uiSounds)) s.holdToActivate = true;
    ImGui::PopStyleColor();

    static bool waitingForKey = false;
    static bool waitingForRelease = false;
    if (s.holdToActivate)
    {
        const std::string bindLabel = waitingForKey ? "PRESS A KEY OR MOUSE BUTTON..." : ("BIND  " + keyName(s.holdVirtualKey));
        if (sButton(bindLabel.c_str(), ImVec2(-1, 30), app->settings.uiSounds))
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
    static bool triggerOpen = true;
    cardBegin("##trigger", triggerOpen ? 166.0f : 54.0f);
    folder("##trigger_fold", &triggerOpen, "TRIGGER", s.uiSounds);
    if (triggerOpen)
    {
    toggleRow("TRIGGER", "Shoots when a detection covers the crosshair", "##trigger_enabled",
              &s.triggerEnabled, kRed);
    sliderIntRow("Shot delay", "##trigger_delay", &s.triggerDelayMs, 0, 250, "%d ms",
                 "Delay before and between shots. Move left for faster firing; move right for a more deliberate response.");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Off by default. Clicking is blocked while this menu is focused.");
    ImGui::PopStyleColor();
    }
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##tracking_tune", 384);
    if (sliderIntRow("FOV capture", "##fov", &s.fovSize, 10, 600, "%d px",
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
        if (sButton(zones[zone], ImVec2(zoneWidth, 28), s.uiSounds)) s.aimZone = zone;
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    sliderIntRow("Vertical offset", "##aim_offset_y", &s.aimOffsetY, -150, 150, "%+d px",
                 "Drag right to move the actual aim point down. Drag left to move it up. This is a direct pixel offset.");
    cardEnd();
    ImGui::EndTable();
}

void drawVisualPage(App* app)
{
    Settings& s = app->settings;
    ImGui::BeginTable("##visual_columns", 2, ImGuiTableFlags_SizingStretchSame);
    ImGui::TableNextColumn();

    cardBegin("##debug_capture", 140);
    bool debugVisible = s.showScreenCapture;
    if (toggleRow("FOV debug window", "Opens a separate square capture preview", "##debug_window", &debugVisible, kCyan))
        app->setDebugVisible(debugVisible);
    toggleRow("Debug annotations", "Draw boxes and markers inside the preview", "##debug_overlay", &s.showDebugOverlay, kCyan);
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

    ImGui::Spacing();
    static bool colorsOpen = true;
    cardBegin("##overlay_colors", colorsOpen ? 248.0f : 54.0f);
    folder("##colors_fold", &colorsOpen, "OVERLAY COLORS", s.uiSounds);
    if (colorsOpen)
    {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Live on both overlay windows.");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    colorRow("##color_fov", "FOV circle", &s.colorFovRing);
    colorRow("##color_boxes", "Target boxes", &s.colorBoxes);
    colorRow("##color_locked", "Locked box", &s.colorLockedBox);
    colorRow("##color_tracer", "Locked tracer", &s.colorTracer);
    colorRow("##color_cross", "Crosshair", &s.colorCrosshair);
    colorRow("##color_head", "Head marker", &s.colorHeadDot);
    }
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##overlay_options", 218);
    sectionTitle("ON-SCREEN VISUALS", "click-through game overlay");
    ImGui::Spacing();
    toggleRow("Target boxes", nullptr, "##boxes", &s.showTargetBoxes, kBlue);
    toggleRow("Locked tracer", nullptr, "##tracer", &s.showTracerLines, kAmber);
    toggleRow("Show FOV circle", nullptr, "##ring", &s.showFovRing, kCyan);
    toggleRow("Crosshair", nullptr, "##crosshair", &s.showCrosshair, kCyan);
    toggleRow("Head marker", nullptr, "##head", &s.showHeadDot, kRed);
    cardEnd();

    ImGui::Spacing();
    static bool perfOpen = true;
    cardBegin("##performance_setup", perfOpen ? 304.0f : 54.0f);
    folder("##perf_fold", &perfOpen, "PERFORMANCE", s.uiSounds);
    if (perfOpen)
    {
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
    }
    cardEnd();
    ImGui::EndTable();
}

void drawSetupPage(App* app)
{
    Settings& s = app->settings;
    ImGui::BeginTable("##setup_columns", 2, ImGuiTableFlags_SizingStretchSame);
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
    if (sButton("USE DEFAULT", ImVec2(modelButtonWidth, 31), s.uiSounds))
        app->useDefaultModel();
    ImGui::SameLine(0, 6);
    if (sButton("IMPORT ONNX", ImVec2(-1, 31), s.uiSounds))
        app->chooseModelFile();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##monitor_setup", 150);
    sectionTitle("DISPLAY", "which monitor the AI watches");
    ImGui::Spacing();
    {
        static std::vector<MonitorInfo> monitors;
        static double lastScan = -1e9;
        if (monitors.empty() || nowMs() - lastScan > 1000.0)
        {
            monitors = listMonitors();
            lastScan = nowMs();
        }
        s.monitorIndex = std::clamp(s.monitorIndex, 0,
                                    static_cast<int>(monitors.size()) - 1);
        const MonitorInfo& current = monitors[static_cast<size_t>(s.monitorIndex)];
        char preview[160]{};
        std::snprintf(preview, sizeof(preview), "%d: %s",
                      s.monitorIndex + 1, current.label.c_str());
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##monitor", preview))
        {
            for (size_t i = 0; i < monitors.size(); ++i)
            {
                char item[160]{};
                std::snprintf(item, sizeof(item), "%d: %s",
                              static_cast<int>(i) + 1, monitors[i].label.c_str());
                const bool selected = static_cast<int>(i) == s.monitorIndex;
                if (ImGui::Selectable(item, selected))
                {
                    s.monitorIndex = static_cast<int>(i);
                    app->requestPipelineRestart();
                }
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Capture centers on this display. Switching restarts the pipeline.");
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::TableNextColumn();
    cardBegin("##interception_setup", 232);
    statusDot(app->interceptionReady() ? kGreen : kAmber, !app->interceptionReady());
    ImGui::SameLine();
    sectionTitle("MOUSE DRIVER", "Interception kernel driver");
    ImGui::Spacing();
    {
        const bool ready = app->interceptionReady();
        const std::string status = app->interceptionStatus();
        ImGui::PushStyleColor(ImGuiCol_Text,
            ImGui::ColorConvertU32ToFloat4(ready ? kGreen : kAmber));
        ImGui::TextWrapped("%s", status.c_str());
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
        ImGui::Text("INPUT %s",
                    app->input && app->input->isReady() ? "READY" : "OFFLINE");
        ImGui::PopStyleColor();
        ImGui::Spacing();
        const float halfWidth = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
        if (sButton("CHECK / REPAIR", ImVec2(halfWidth, 30), s.uiSounds))
            app->refreshInterceptionDriver(true); // explicit click: may show one UAC prompt
        ImGui::SameLine(0, 6);
        static std::string testDetail;
        if (sButton("TEST +50PX MOVE", ImVec2(-1, 30), s.uiSounds))
        {
            std::string detail;
            app->testInterceptionMove(detail);
            testDetail = detail;
        }
        if (!testDetail.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
            ImGui::TextWrapped("%s", testDetail.c_str());
            ImGui::PopStyleColor();
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
            ImGui::TextWrapped("Sends +50px on X through the driver.");
            ImGui::PopStyleColor();
        }
    }
    cardEnd();

    ImGui::Spacing();
    cardBegin("##appearance_setup", 152);
    sectionTitle("APPEARANCE", "switches instantly");
    ImGui::Spacing();
    static const char* themes[] = { "Arctic White", "Void Purple", "Crimson", "Abyss" };
    int theme = std::clamp(s.uiTheme, 0, 3);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::Combo("##theme", &theme, themes, 4))
    {
        s.uiTheme = theme;
        applyStyle(theme);
    }
    toggleRow("Interface sounds", "Hover tick and click blip on buttons", "##ui_sounds", &s.uiSounds, kCyan);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kMuted));
    ImGui::TextWrapped("Theme is saved with the rest of your configuration.");
    ImGui::PopStyleColor();
    cardEnd();

    ImGui::Spacing();
    cardBegin("##config_actions", 88);
    const float actionWidth = (ImGui::GetContentRegionAvail().x - 12.0f) / 3.0f;
    if (sButton("SAVE", ImVec2(actionWidth, 32), s.uiSounds)) s.save(app->configPath);
    ImGui::SameLine(0, 6);
    if (sButton("RELOAD", ImVec2(actionWidth, 32), s.uiSounds))
    {
        s.load(app->configPath);
        applyStyle(s.uiTheme);
        app->requestPipelineRestart();
        app->setDebugVisible(s.showScreenCapture);
    }
    ImGui::SameLine(0, 6);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kRed));
    if (sButton("EXIT", ImVec2(-1, 30), s.uiSounds)) app->wantExit = true;
    ImGui::PopStyleColor();
    cardEnd();
    ImGui::EndTable();
}

} // namespace

void applyStyle(int theme)
{
    switch (std::clamp(theme, 0, 3))
    {
        case 1: // Void Purple - the inverse of Arctic: black glass, purple accent
            kBg = IM_COL32(13, 10, 19, 255); kPanel = IM_COL32(23, 18, 34, 255);
            kPanelHover = IM_COL32(36, 27, 51, 255); kBorder = IM_COL32(58, 44, 82, 255);
            kText = IM_COL32(241, 234, 251, 255); kMuted = IM_COL32(154, 139, 181, 255);
            kCyan = IM_COL32(180, 120, 255, 255); kBlue = IM_COL32(139, 124, 246, 255);
            kGreen = IM_COL32(74, 222, 128, 255); kRed = IM_COL32(251, 113, 133, 255);
            kAmber = IM_COL32(251, 191, 36, 255); kButtonBg = IM_COL32(30, 22, 41, 255);
            kSelected = IM_COL32(59, 35, 101, 255); break;
        case 2: // Crimson - near-black red
            kBg = IM_COL32(16, 11, 12, 255); kPanel = IM_COL32(26, 18, 20, 255);
            kPanelHover = IM_COL32(42, 27, 30, 255); kBorder = IM_COL32(74, 42, 48, 255);
            kText = IM_COL32(249, 236, 236, 255); kMuted = IM_COL32(176, 142, 147, 255);
            kCyan = IM_COL32(244, 63, 94, 255); kBlue = IM_COL32(96, 165, 250, 255);
            kGreen = IM_COL32(52, 211, 153, 255); kRed = IM_COL32(239, 68, 68, 255);
            kAmber = IM_COL32(245, 158, 11, 255); kButtonBg = IM_COL32(34, 20, 24, 255);
            kSelected = IM_COL32(76, 29, 36, 255); break;
        case 3: // Abyss - deep navy, cyan glow
            kBg = IM_COL32(7, 13, 22, 255); kPanel = IM_COL32(12, 22, 34, 255);
            kPanelHover = IM_COL32(20, 35, 52, 255); kBorder = IM_COL32(31, 58, 82, 255);
            kText = IM_COL32(232, 244, 255, 255); kMuted = IM_COL32(126, 147, 168, 255);
            kCyan = IM_COL32(34, 211, 238, 255); kBlue = IM_COL32(56, 189, 248, 255);
            kGreen = IM_COL32(45, 212, 191, 255); kRed = IM_COL32(248, 113, 113, 255);
            kAmber = IM_COL32(251, 191, 36, 255); kButtonBg = IM_COL32(16, 28, 42, 255);
            kSelected = IM_COL32(14, 58, 74, 255); break;
        default: // Arctic white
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
        page = drawNavigation(page, app->settings.uiSounds);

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

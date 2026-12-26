#include "input/gamepad_input.h"

#include "core/logger.h"

#include <ViGEm/Client.h>

#include <XInput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#pragma comment(lib, "xinput.lib")

namespace ua
{

GamepadInput::~GamepadInput()
{
    if (m_target && m_client)
    {
        // Center the stick before unplugging so nothing sticks deflected.
        m_rx = 0;
        m_ry = 0;
        m_buttons = 0;
        m_trigger = 0;
        pushReport();
        vigem_target_remove(m_client, m_target);
        vigem_target_free(m_target);
    }
    if (m_client)
    {
        vigem_disconnect(m_client);
        vigem_free(m_client);
    }
    m_target = nullptr;
    m_client = nullptr;
    m_live = false;
}

bool GamepadInput::initialize()
{
    if (m_live)
        return true;

    m_client = vigem_alloc();
    if (!m_client)
    {
        m_detail = "ViGEm client alloc failed.";
        return false;
    }
    VIGEM_ERROR err = vigem_connect(m_client);
    if (!VIGEM_SUCCESS(err))
    {
        vigem_free(m_client);
        m_client = nullptr;
        if (err == VIGEM_ERROR_BUS_NOT_FOUND)
            m_detail = "ViGEmBus not installed. Run: winget install --id ViGEm.ViGEmBus, reboot, retry.";
        else
            m_detail = "ViGEmBus connect failed.";
        Logger::warn("Gamepad unavailable: " + m_detail);
        return false;
    }

    m_target = vigem_target_x360_alloc();
    if (!m_target)
    {
        m_detail = "Virtual pad alloc failed.";
        return false;
    }
    err = vigem_target_add(m_client, m_target);
    if (!VIGEM_SUCCESS(err))
    {
        vigem_target_free(m_target);
        m_target = nullptr;
        m_detail = "Virtual pad plug-in failed (no free slot?).";
        Logger::warn("Gamepad unavailable: " + m_detail);
        return false;
    }

    m_live = true;
    m_detail.clear();
    pushReport(); // centered, neutral
    Logger::info("GamepadInput ready (ViGEm Xbox 360)");
    return true;
}

bool GamepadInput::pushReport()
{
    if (!m_client || !m_target)
        return false;
    XUSB_REPORT report{};
    report.wButtons = m_buttons;
    report.bLeftTrigger = 0;
    report.bRightTrigger = m_trigger;
    report.sThumbLX = 0;
    report.sThumbLY = 0;
    report.sThumbRX = m_rx;
    report.sThumbRY = m_ry;
    return VIGEM_SUCCESS(vigem_target_x360_update(m_client, m_target, report));
}

void GamepadInput::moveRelative(int dx, int dy)
{
    if (!m_live)
        return;

    if (dx == 0 && dy == 0)
    {
        // Recenter (also the unlock signal from the aim controller).
        if (m_rx != 0 || m_ry != 0)
        {
            m_rx = 0;
            m_ry = 0;
            pushReport();
        }
        return;
    }

    // Proportional deflection: full stick at m_scale px of error. Same
    // humanized shaping as the mouse back ends is unnecessary here — the
    // stick IS velocity control, and the closed loop re-aims every tick.
    const float fx = std::clamp(static_cast<float>(dx) / m_scale, -1.0f, 1.0f);
    const float fy = std::clamp(static_cast<float>(dy) / m_scale, -1.0f, 1.0f);
    m_rx = static_cast<short>(std::lround(fx * 32767.0f));
    m_ry = static_cast<short>(std::lround((m_invertY ? -fy : fy) * 32767.0f));
    pushReport();
}

void GamepadInput::clickLeft()
{
    if (!m_live)
        return;
    // Right trigger pull = the game's own fire input.
    m_trigger = 255;
    pushReport();
    Sleep(40);
    m_trigger = 0;
    pushReport();
}

void GamepadInput::holdTest(int ms)
{
    if (!m_live)
        return;
    m_held = true;
    m_rx = 32767;
    m_ry = 0;
    pushReport();
    Sleep(static_cast<DWORD>(ms > 0 ? ms : 0));
    m_rx = 0;
    m_ry = 0;
    m_held = false;
    pushReport();
}

std::string GamepadInput::selfTest()
{
    if (!m_live)
        return "Pad offline.";
    // Snapshot all XInput slots, deflect, re-poll: the slot whose thumbstick
    // follows us proves our reports land in OS XInput state.
    struct Slot
    {
        bool present = false;
        SHORT rx = 0;
    };
    Slot before[4]{};
    for (DWORD i = 0; i < 4; ++i)
    {
        XINPUT_STATE st{};
        if (XInputGetState(i, &st) == ERROR_SUCCESS)
        {
            before[i].present = true;
            before[i].rx = st.Gamepad.sThumbRX;
        }
    }
    m_rx = 16000;
    m_ry = 0;
    pushReport();
    Sleep(150);
    int hit = -1;
    SHORT seen = 0;
    for (DWORD i = 0; i < 4; ++i)
    {
        XINPUT_STATE st{};
        if (XInputGetState(i, &st) != ERROR_SUCCESS)
            continue;
        if (st.Gamepad.sThumbRX >= 15000 && before[i].rx < 15000)
        {
            hit = static_cast<int>(i);
            seen = st.Gamepad.sThumbRX;
        }
    }
    m_rx = 0;
    m_ry = 0;
    pushReport();
    char buf[160]{};
    if (hit >= 0)
        snprintf(buf, sizeof(buf), "SELF-TEST PASS: XInput slot %d follows (RX %+d).", hit, seen);
    else
    {
        int present = 0;
        for (auto& s : before)
            if (s.present)
                ++present;
        snprintf(buf, sizeof(buf),
                 "SELF-TEST FAIL: no XInput slot moved (%d pad(s) present).", present);
    }
    Logger::info(std::string("gamepad: ") + buf);
    return buf;
}

} // namespace ua

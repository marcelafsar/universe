#pragma once

#include "input/iinput.h"

#include <windows.h>

#include <cstdio>
#include <string>

struct _VIGEM_CLIENT_T;
struct _VIGEM_TARGET_T;

namespace ua
{

// Virtual Xbox 360 gamepad behind IInput (ViGEmBus + ViGEmClient).
//
// Fortnite listens to XInput controllers as first-class input (with aim
// assist), and EAC does not filter gamepad streams the way it filters
// synthetic mouse streams. Aim deltas drive the RIGHT STICK: each move
// deflects proportionally to the pixel offset, re-evaluated every tick
// (closed loop). A (0,0) move recenters the stick — the aim controller
// emits one when the lock drops so the camera never drifts.
// Clicks pull the RIGHT TRIGGER (the game's own fire input).
class GamepadInput : public IInput
{
public:
    GamepadInput() = default;
    ~GamepadInput() override;

    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;

    bool initialize() override;
    void moveRelative(int dx, int dy) override;
    void clickLeft() override;
    bool isReady() const override { return m_client && m_target && m_live; }
    std::string transport() const override { return "ViGEm Xbox 360"; }
    std::string detail() const override
    {
        if (!m_live)
            return m_detail;
        char buf[96]{};
        snprintf(buf, sizeof(buf), "ViGEm Xbox 360 live (stick R %+d,%+d)%s",
                 m_rx, m_ry, m_held ? " HELD" : "");
        return buf;
    }
    // Holds a full-right deflection for ms milliseconds (diagnostic), then
    // recenters. Visible as camera turn wherever a pad works.
    void holdTest(int ms) override;
    // Polls XInput slots before/after a deflection: proves whether our
    // reports land in the OS XInput state the game polls.
    std::string selfTest() override;

    void setStickScale(float pixelsAtFullDeflection)
    {
        m_scale = pixelsAtFullDeflection > 1.0f ? pixelsAtFullDeflection : 1.0f;
    }
    void setInvertY(bool invert) { m_invertY = invert; }

private:
    bool pushReport();

    _VIGEM_CLIENT_T* m_client = nullptr;
    _VIGEM_TARGET_T* m_target = nullptr;
    bool m_live = false;
    std::string m_detail;

    float m_scale = 120.0f; // px of aim error = full stick deflection
    bool m_invertY = true;  // screen Y grows down, stick Y grows up

    short m_rx = 0;
    short m_ry = 0;
    unsigned short m_buttons = 0;
    unsigned char m_trigger = 0;
    bool m_held = false;
};

} // namespace ua

#pragma once

#include "input/iinput.h"

#include <windows.h>

namespace ua
{

// Plain Win32 SendInput back end behind IInput.
//
// No driver, no install, always available. Some anti-cheat builds strip or
// ignore synthetic SendInput, which is why the Interception driver and the
// Arduino USB mouse exist alongside this. Kept as the universal fallback so
// aim moves still work where nothing is blocked.
class SendInputInput : public IInput
{
public:
    SendInputInput() = default;
    ~SendInputInput() override = default;

    bool initialize() override { m_ready = true; return true; }
    void moveRelative(int dx, int dy) override;
    void clickLeft() override;
    bool isReady() const override { return m_ready; }

private:
    bool m_ready = false;
};

} // namespace ua

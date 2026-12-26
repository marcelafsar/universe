#pragma once

#include "input/iinput.h"

#include <winsock2.h>
#include <windows.h>

#include <string>

namespace ua
{

// Raspberry Pi USB HID mouse behind IInput (daemon in pi/uamouse/).
// The Pi Zero presents as a REAL USB mouse to this PC (hardware USB
// interrupts, genuine HID reports) while taking move orders over TCP/WiFi.
// No drivers, no kernel anything on either PC side, works with Memory
// Integrity on, invisible by physics — same shape as the Arduino path with
// no cable-flashing ritual.
//
// Wire protocol (TCP, port 7331): same 7-byte packets as the Arduino
// firmware: [0xAA, dx_lo, dx_hi, dy_lo, dy_hi, buttons, checksum].
// Handshake: send 0x55, expect "UAOK".
class PiMouseInput : public IInput
{
public:
    PiMouseInput() = default;
    ~PiMouseInput() override;

    PiMouseInput(const PiMouseInput&) = delete;
    PiMouseInput& operator=(const PiMouseInput&) = delete;

    bool initialize() override;
    void moveRelative(int dx, int dy) override;
    void clickLeft() override;
    bool isReady() const override { return m_sock != INVALID_SOCKET; }
    std::string transport() const override { return m_host; }
    std::string detail() const override { return m_detail; }

    void setHost(const std::string& host) { m_hostHint = host; }
    void setPort(int port) { m_portHint = port; }

private:
    bool connectHost(const std::string& host, int port);
    bool handshake();
    bool sendPacket(int dx, int dy, unsigned char buttons);

    std::string m_hostHint;
    int m_portHint = 0;
    std::string m_host = "pimouse";
    std::string m_detail;
    SOCKET m_sock = INVALID_SOCKET;
    unsigned char m_buttons = 0;
};

} // namespace ua

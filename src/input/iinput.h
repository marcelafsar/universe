#pragma once

namespace ua
{

// Abstraction over mouse-movement back ends so the aim controller doesn't
// care whether moves go through the Interception driver or SendInput.
class IInput
{
public:
    virtual ~IInput() = default;

    // Initialize the back end. Returns false if unavailable.
    virtual bool initialize() = 0;

    // Move the mouse by a relative delta in "counts" (driver units).
    virtual void moveRelative(int dx, int dy) = 0;

    // Emit one left-button press and release through the active input backend.
    virtual void clickLeft() = 0;

    virtual bool isReady() const = 0;
};

} // namespace ua

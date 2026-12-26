#pragma once

#include "input/iinput.h"
#include "core/config.h"

#include <memory>

namespace ua
{

// Creates the input back end selected by settings.inputMethod:
// "pimouse" (Raspberry Pi USB mouse, preferred bypass), "gamepad" (ViGEm
// Xbox 360 pad), "interception" (kernel driver), or "sendinput" (universal
// fallback). Each choice falls through to the next when unavailable so the
// pipeline never ends up with a silently dead input.
std::unique_ptr<IInput> createInput(const Settings& settings);

} // namespace ua

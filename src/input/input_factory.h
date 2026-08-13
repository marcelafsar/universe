#pragma once

#include "input/iinput.h"
#include "core/config.h"

#include <memory>

namespace ua
{

// Creates the input back end. Interception is the preferred driver-level
// path; a SendInput fallback can be added behind the same IInput interface.
std::unique_ptr<IInput> createInput(const Settings& settings);

} // namespace ua

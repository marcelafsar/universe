#pragma once

#include "capture/game_capture.h"
#include "core/config.h"

#include <memory>

namespace ua
{

// Creates the capture source selected in settings.
//   "dxgi" -> GameCapture (DXGI Desktop Duplication back end)
//   "obs"  -> GameCapture with OBS hook back end (once provided)
std::unique_ptr<GameCapture> createCapture(const Settings& settings);

} // namespace ua

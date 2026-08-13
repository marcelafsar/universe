#include "capture/capture_factory.h"

#include "core/logger.h"

namespace ua
{

std::unique_ptr<GameCapture> createCapture(const Settings& settings)
{
    auto capture = std::make_unique<GameCapture>(
        settings.screenWidth,
        settings.screenHeight,
        settings.captureWidth,
        settings.captureHeight,
        settings.targetWindowTitle);

    if (settings.captureMethod == "obs")
        Logger::info("Capture method: obs (OBS hook)");
    else
        Logger::info("Capture method: dxgi (Desktop Duplication)");

    return capture;
}

} // namespace ua

#include "aim/aim_controller.h"

#include <cstdio>
#include <vector>

namespace
{

class RecordingInput final : public ua::IInput
{
public:
    bool initialize() override { return true; }
    void moveRelative(int moveX, int moveY) override { dx = moveX; dy = moveY; }
    void clickLeft() override { ++clicks; }
    bool isReady() const override { return true; }

    int dx = 0;
    int dy = 0;
    int clicks = 0;
};

std::pair<int, int> runZone(int zone, int offsetX, int offsetY)
{
    ua::Settings settings;
    settings.trackingEnabled = true;
    settings.holdToActivate = false;
    // Legacy-path regression: the enhanced tracker is covered by low_fov_smoke.
    settings.enhancedLowFov = false;
    settings.trackingSpeed = 300;
    settings.trackingDamp = 0;
    settings.smoothing = 0.0f;
    settings.deadzone = 0.5f;
    settings.confidenceThreshold = 10;
    settings.aimZone = zone;
    settings.aimOffsetX = offsetX;
    settings.aimOffsetY = offsetY;

    RecordingInput input;
    ua::AimController controller;
    controller.setInput(&input);
    controller.updateSettings(settings);

    const std::vector<ua::Detection> detections{ { 60.0f, 20.0f, 80.0f, 140.0f, 1.0f, 0 } };
    for (int frame = 0; frame < 5; ++frame)
        controller.tick(detections, 200, 200);
    return { input.dx, input.dy };
}

int runMovingTargetAfterBriefMiss()
{
    ua::Settings settings;
    settings.trackingEnabled = true;
    settings.holdToActivate = false;
    settings.enhancedLowFov = false;
    settings.trackingSpeed = 180;
    settings.trackingDamp = 20;
    settings.smoothing = 0.35f;
    settings.deadzone = 0.5f;
    settings.confidenceThreshold = 10;
    settings.aimZone = 2;

    RecordingInput input;
    ua::AimController controller;
    controller.setInput(&input);
    controller.updateSettings(settings);

    std::vector<ua::Detection> target{ { 80.0f, 42.0f, 40.0f, 100.0f, 1.0f, 0 } };
    for (int frame = 0; frame < 3; ++frame)
        controller.tick(target, 200, 200);

    input.dx = 0;
    input.dy = 0;
    controller.tick({}, 200, 200); // a single detector miss must preserve lock history
    target[0].x += 32.0f;
    controller.tick(target, 200, 200);
    return input.dx;
}

} // namespace

int main()
{
    const auto head = runZone(0, 0, 0);
    const auto chest = runZone(1, 0, 0);
    const auto body = runZone(2, 0, 0);
    const auto offset = runZone(1, 30, 40);
    const int movingResponse = runMovingTargetAfterBriefMiss();

    std::printf("head=(%d,%d) chest=(%d,%d) body=(%d,%d) offset=(%d,%d) moving=%d\n",
                head.first, head.second, chest.first, chest.second,
                body.first, body.second, offset.first, offset.second, movingResponse);

    const bool zonesSeparated = head.second < chest.second && chest.second < body.second;
    const bool offsetsApplied = offset.first > chest.first && offset.second > chest.second;
    return zonesSeparated && offsetsApplied && movingResponse > 0 ? 0 : 1;
}

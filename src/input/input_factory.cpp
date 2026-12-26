#include "input/input_factory.h"

#include "input/pimouse_input.h"
#include "input/gamepad_input.h"
#include "input/interception_input.h"
#include "input/sendinput_input.h"
#include "core/logger.h"

namespace ua
{

std::unique_ptr<IInput> createInput(const Settings& settings)
{
    // Preferred order follows settings.inputMethod ("pimouse" | "gamepad" |
    // "interception" | "sendinput"). Each back end falls through to the next
    // when unavailable so the pipeline never ends up with a silently dead
    // input. Legacy "fortnite"/"arduino" configs map to "pimouse".
    std::string method = settings.inputMethod;
    if (method == "fortnite" || method == "arduino")
        method = "pimouse";

    auto tryMake = [](const char* name, std::unique_ptr<IInput> backend) -> std::unique_ptr<IInput> {
        if (backend->initialize())
        {
            Logger::info(std::string("Input backend ready: ") + name);
            return backend;
        }
        Logger::warn(std::string("Input backend unavailable: ") + name);
        return nullptr;
    };

    if (method == "pimouse")
    {
        auto pi = std::make_unique<PiMouseInput>();
        if (!settings.piHost.empty())
            pi->setHost(settings.piHost);
        if (settings.piPort > 0)
            pi->setPort(settings.piPort);
        if (auto input = tryMake("Raspberry Pi USB mouse", std::move(pi)))
            return input;
        // Fall through: gamepad, Interception, then SendInput.
        auto pad = std::make_unique<GamepadInput>();
        pad->setStickScale(settings.gamepadStickScale);
        pad->setInvertY(settings.gamepadInvertY);
        if (auto input = tryMake("ViGEm Xbox 360 gamepad", std::move(pad)))
            return input;
        if (auto input = tryMake("Interception", std::make_unique<InterceptionInput>()))
            return input;
        auto fallback = std::make_unique<SendInputInput>();
        fallback->initialize();
        return fallback;
    }

    if (method == "gamepad")
    {
        auto pad = std::make_unique<GamepadInput>();
        pad->setStickScale(settings.gamepadStickScale);
        pad->setInvertY(settings.gamepadInvertY);
        if (auto input = tryMake("ViGEm Xbox 360 gamepad", std::move(pad)))
            return input;
        // Fall through: Interception, then SendInput.
        if (auto input = tryMake("Interception", std::make_unique<InterceptionInput>()))
            return input;
        auto fallback = std::make_unique<SendInputInput>();
        fallback->initialize();
        return fallback;
    }

    if (method == "sendinput")
    {
        auto input = std::make_unique<SendInputInput>();
        input->initialize();
        Logger::info("Input backend ready: SendInput");
        return input;
    }

    // Default: "interception".
    if (auto input = tryMake("Interception", std::make_unique<InterceptionInput>()))
        return input;

    Logger::warn("Interception unavailable - falling back to SendInput (may be blocked in-game)");
    auto fallback = std::make_unique<SendInputInput>();
    fallback->initialize();
    return fallback;
}

} // namespace ua

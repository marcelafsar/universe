#include "input/input_factory.h"

#include "input/interception_input.h"
#include "core/logger.h"

namespace ua
{

std::unique_ptr<IInput> createInput(const Settings& settings)
{
    (void)settings;
    auto input = std::make_unique<InterceptionInput>();
    if (input->initialize())
        return input;

    Logger::warn("Interception unavailable - aim moves will be disabled");
    return input; // returns a non-ready input; pipeline handles it
}

} // namespace ua

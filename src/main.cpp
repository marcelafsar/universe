#include "gui/app.h"
#include "core/logger.h"

#include <windows.h>
#include <filesystem>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const std::filesystem::path exeDir = std::filesystem::path(buf).parent_path();

    ua::Logger::instance().init(exeDir / "logs");

    ua::App app;
    const int code = app.run();

    app.settings.save(app.configPath);
    ua::Logger::info("Universe AI exited with code " + std::to_string(code));
    return code;
}

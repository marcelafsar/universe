#include "gui/app.h"
#include "core/logger.h"

#include <windows.h>
#include <cstdio>
#include <filesystem>

// Last-resort crash breadcrumb: logs the exception code + fault address so
// a crash report always says WHERE instead of just disappearing.
static LONG WINAPI uaCrashFilter(EXCEPTION_POINTERS* ep)
{
    char buf[160]{};
    snprintf(buf, sizeof(buf), "FATAL exception 0x%08lX at %p",
             ep->ExceptionRecord->ExceptionCode,
             ep->ExceptionRecord->ExceptionAddress);
    ua::Logger::error(buf);
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    SetUnhandledExceptionFilter(uaCrashFilter);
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

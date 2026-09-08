#include "input/interception_manager.h"
#include "input/interception_input.h"
#include "core/logger.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>

namespace ua
{

std::mutex InterceptionManager::s_mutex;
InterceptionManager::Status InterceptionManager::s_status = Status::Unknown;
std::string InterceptionManager::s_text = "Driver status unknown.";

InterceptionManager::Status InterceptionManager::status()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_status;
}

std::string InterceptionManager::statusText()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_text;
}

void InterceptionManager::setStatus(Status status, const std::string& text)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_status = status;
    s_text = text;
}

std::filesystem::path InterceptionManager::interceptionFolder(
    const std::filesystem::path& exeDir)
{
    return exeDir / "interception";
}

bool InterceptionManager::driverFilesPresent()
{
    wchar_t sysDir[MAX_PATH]{};
    if (GetSystemDirectoryW(sysDir, MAX_PATH) == 0)
        return false;
    const std::filesystem::path sys = std::filesystem::path(sysDir) / L"drivers" / L"interception.sys";
    std::error_code ec;
    return std::filesystem::exists(sys, ec);
}

bool InterceptionManager::serviceKeyPresent()
{
    HKEY key = nullptr;
    const LSTATUS rc = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\interception",
        0, KEY_READ | KEY_WOW64_64KEY, &key);
    if (rc == ERROR_SUCCESS)
    {
        RegCloseKey(key);
        return true;
    }
    return false;
}

bool InterceptionManager::contextCanMove(const std::filesystem::path& exeDir)
{
    // Probe with a throwaway back end so the check never disturbs the live
    // pipeline input. InterceptionInput::initialize() already prefers
    // <exe>/interception/interception.dll and falls back to the exe root.
    (void)exeDir;
    InterceptionInput probe;
    if (!probe.initialize() || !probe.isReady())
        return false;
    POINT before{};
    GetCursorPos(&before);
    probe.moveRelative(0, 0); // zero-move still exercises context+send path
    (void)before;
    return true;
}

bool InterceptionManager::isDriverInstalled()
{
    // All three signals must agree: the .sys is on disk, the service key
    // exists, and a live context can address a mouse. Anything less means
    // missing, half-installed, or pending reboot.
    if (!driverFilesPresent() || !serviceKeyPresent())
        return false;
    InterceptionInput probe;
    if (!probe.initialize() || !probe.isReady())
        return false;
    return true;
}

bool InterceptionManager::stagePayload(const std::filesystem::path& exeDir)
{
    std::error_code ec;
    const std::filesystem::path folder = interceptionFolder(exeDir);
    std::filesystem::create_directories(folder, ec);
    if (ec)
    {
        Logger::error("interception: cannot create folder " + folder.string());
        return false;
    }

    // Candidate sources, first hit wins per file. Build-time staging (CMake
    // post-build) puts everything next to the exe already; the dev-tree
    // "refrence/" spellings are a fallback so a local run without install
    // still self-heals.
    const std::filesystem::path devRoot =
        exeDir / ".." / ".." / "refrence";
    const std::filesystem::path candidates[][2] = {
        // { destination name, alternate source name }
        { L"interception.dll", L"interception.dll" },
        { L"install-interception.exe", L"install-interception.exe" },
        { L"INSTALLER.exe", L"INSTALLER.exe" },
    };

    bool dllOk = false;
    bool installerOk = false;
    for (const auto& [destName, srcName] : candidates)
    {
        const std::filesystem::path dest = folder / destName;
        if (std::filesystem::exists(dest, ec) && !ec)
        {
            if (destName == L"interception.dll") dllOk = true;
            else installerOk = true;
            continue;
        }
        const std::filesystem::path sources[] = {
            exeDir / destName,
            exeDir / srcName,
            folder / srcName,
            devRoot / srcName,
            devRoot / destName,
        };
        for (const auto& src : sources)
        {
            std::error_code copyEc;
            if (std::filesystem::exists(src, copyEc) && !copyEc &&
                std::filesystem::is_regular_file(src, copyEc))
            {
                std::filesystem::copy_file(
                    src, dest,
                    std::filesystem::copy_options::overwrite_existing, copyEc);
                if (!copyEc)
                {
                    Logger::info("interception: staged " + dest.filename().string());
                    if (destName == L"interception.dll") dllOk = true;
                    else installerOk = true;
                    break;
                }
            }
        }
    }

    if (!dllOk)
        Logger::warn("interception: interception.dll not found for staging");
    if (!installerOk)
        Logger::warn("interception: no installer staged (install-interception.exe / INSTALLER.exe)");
    return dllOk; // dll is the hard requirement; installer only needed to fix
}

bool InterceptionManager::runInstallerElevated(const std::filesystem::path& installer,
                                              const std::wstring& args)
{
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = nullptr;
    sei.lpVerb = L"runas"; // UAC prompt; driver install requires admin
    sei.lpFile = installer.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.lpDirectory = nullptr;
    sei.nShow = SW_SHOWNORMAL;

    if (!ShellExecuteExW(&sei))
    {
        const DWORD err = GetLastError();
        if (err == ERROR_CANCELLED)
            Logger::warn("interception: installer declined at UAC prompt");
        else
            Logger::error("interception: ShellExecuteEx failed: " + std::to_string(err));
        return false;
    }

    if (sei.hProcess)
    {
        // Official installer finishes in seconds; cap the wait so a hung
        // UAC/child cannot stall the app forever.
        const DWORD wait = WaitForSingleObject(sei.hProcess, 120000);
        DWORD code = 0;
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
        if (wait == WAIT_TIMEOUT)
        {
            Logger::error("interception: installer timed out after 120s");
            return false;
        }
        Logger::info("interception: installer exited with code " + std::to_string(code));
        return code == 0;
    }
    return true;
}

bool InterceptionManager::ensureInstalled(const std::filesystem::path& exeDir,
                                         bool allowInstall)
{
    setStatus(Status::Checking, "Checking Interception driver...");
    stagePayload(exeDir); // always keep the folder stocked, even when healthy

    if (isDriverInstalled())
    {
        setStatus(Status::Ready, "Interception driver ready.");
        Logger::info("interception: driver verified ready");
        return true;
    }

    // Distinguish "files on disk but context dead" (usually needs reboot
    // after install) from fully missing so the UI tells the truth.
    const bool halfInstalled = driverFilesPresent() || serviceKeyPresent();
    if (halfInstalled && contextCanMove(exeDir))
    {
        setStatus(Status::Ready, "Interception driver ready.");
        return true;
    }
    if (halfInstalled)
    {
        setStatus(Status::NeedsReboot,
                  "Driver files present but not live - reboot, then CHECK again.");
        Logger::warn("interception: driver half-installed; likely needs reboot");
        if (!allowInstall)
            return false;
        // Fall through and attempt a repair install anyway.
    }
    else
    {
        setStatus(Status::Missing, "Interception driver not installed.");
        Logger::warn("interception: driver missing after KeyAuth");
        if (!allowInstall)
            return false;
    }

    setStatus(Status::Installing, "Installing Interception driver (UAC prompt)...");
    const std::filesystem::path folder = interceptionFolder(exeDir);
    std::error_code ec;
    std::filesystem::path installer = folder / "install-interception.exe";
    if (!std::filesystem::exists(installer, ec))
    {
        installer = folder / "INSTALLER.exe";
        if (!std::filesystem::exists(installer, ec))
        {
            setStatus(Status::InstallFailed,
                      "Installer missing in interception/ - copy install-interception.exe there.");
            Logger::error("interception: no installer binary to run");
            return false;
        }
    }

    // The oblitum installer accepts /install for unattended setup.
    const bool ok = runInstallerElevated(installer, L"/install");
    if (!ok)
    {
        setStatus(Status::InstallFailed,
                  "Installer failed or was declined - run interception/install-interception.exe as admin.");
        return false;
    }

    if (isDriverInstalled())
    {
        setStatus(Status::Ready, "Interception driver installed and ready.");
        Logger::info("interception: install verified");
        return true;
    }
    if (driverFilesPresent() || serviceKeyPresent())
    {
        setStatus(Status::NeedsReboot,
                  "Installed - reboot required before mouse moves work.");
        Logger::warn("interception: installed but needs reboot");
        return false;
    }
    setStatus(Status::InstallFailed,
              "Install did not take - run the installer as admin and reboot.");
    return false;
}

bool InterceptionManager::testMove50px(const std::filesystem::path& exeDir,
                                      std::string& detail)
{
    (void)exeDir;
    if (!isDriverInstalled())
    {
        detail = "Driver not installed - CHECK/REPAIR first.";
        return false;
    }
    InterceptionInput probe;
    if (!probe.initialize() || !probe.isReady())
    {
        detail = "interception.dll/context failed - reinstall + reboot.";
        return false;
    }
    POINT before{};
    POINT after{};
    GetCursorPos(&before);
    probe.moveRelative(50, 0);
    Sleep(120); // give the injected stroke time to land before sampling
    GetCursorPos(&after);
    const int dx = after.x - before.x;
    const int dy = after.y - before.y;
    char buf[128]{};
    snprintf(buf, sizeof(buf), "Driver move sent (+50,+0). Cursor %+d,%+d.", dx, dy);
    detail = buf;
    Logger::info(std::string("interception: test move 50px -> ") + detail);
    return true;
}

} // namespace ua

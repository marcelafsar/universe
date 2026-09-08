#pragma once

#include <filesystem>
#include <mutex>
#include <string>

namespace ua
{

// Owns everything about the Interception mouse driver lifecycle:
//
//   KeyAuth OK -> isDriverInstalled()? -> no -> stage payload into
//   <exe>/interception/ -> run installer elevated -> re-verify.
//
// The UI polls statusText()/status() and offers a "TEST +50PX" button that
// pushes one relative move through the live input back end.
class InterceptionManager
{
public:
    enum class Status
    {
        Unknown,
        Checking,
        Ready,
        Missing,
        Installing,
        InstallFailed,
        NeedsReboot,
    };

    static Status status();
    static std::string statusText();

    // Fast, non-privileged probe. Returns true when the kernel driver is
    // present AND a live interception context can address a mouse device.
    static bool isDriverInstalled();

    // Full flow used right after KeyAuth succeeds. Stages
    // <exe>/interception/ (dll + installers), runs the installer elevated
    // when the driver is missing, then re-verifies. Never throws.
    // allowInstall=false performs check + staging only (used by the UI
    // "CHECK" button so a click never triggers a UAC prompt by surprise;
    // the repair path passes true).
    static bool ensureInstalled(const std::filesystem::path& exeDir,
                                bool allowInstall = true);

    // Guarantees <exe>/interception/ exists and holds interception.dll plus
    // at least one installer. Returns true when the folder is usable.
    static bool stagePayload(const std::filesystem::path& exeDir);

    // Moves the cursor +50px on X through the driver. On success fills
    // detail with the measured cursor delta (e.g. "moved +50,+0").
    // Returns false when the driver is not usable, with the reason in detail.
    static bool testMove50px(const std::filesystem::path& exeDir,
                             std::string& detail);

private:
    static void setStatus(Status status, const std::string& text);
    static bool driverFilesPresent();
    static bool serviceKeyPresent();
    static bool contextCanMove(const std::filesystem::path& exeDir);
    static bool runInstallerElevated(const std::filesystem::path& installer,
                                     const std::wstring& args);
    static std::filesystem::path interceptionFolder(const std::filesystem::path& exeDir);

    static std::mutex s_mutex;
    static Status s_status;
    static std::string s_text;
};

} // namespace ua

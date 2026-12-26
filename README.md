# Universe AI

**Real-time visual assistance for Windows players, including people with cerebral palsy.** Universe AI watches the center of a chosen display, highlights detected targets and can assist with aiming. You can check the live preview before enabling any movement.

[Install on Windows](#install-on-windows) · [First session](#first-session) · [Controls](#controls) · [Troubleshooting](#troubleshooting)

## Install on Windows

Start with **Windows 10 or 11 x64**, a working graphics driver, internet access and a Universe AI license key. You may need administrator approval for Microsoft setup and the optional mouse driver. Allow several GB of free space for the C++ tools.

1. Extract the **entire project** into a writable folder such as `C:\Users\YourName\UniverseAI`. Keep `src`, `scripts`, `third_party` and `refrence` together.
2. Double-click **[install.bat](install.bat)** in the top folder. Run it normally. Windows will prompt for elevation when needed.
3. Let Microsoft setup finish and keep the console open while the app compiles. If setup requests a restart, restart Windows and run `install.bat` again.
4. Choose whether to install **Interception**. Press **Enter** to skip it for preview, or type **Y** for the default mouse output. The bundled installer is unsigned and installs a system-wide driver. Only proceed if you trust your copy. Restart Windows before using newly installed mouse output.
5. Universe AI opens after setup. Enter your license key and select **Unlock**.

**Next time**, open **UniverseAi.exe** from `build\install` on your computer. Keep the executable beside its models and DLLs. To update the build after a source change, close the app and run `install.bat` again.

<details>
<summary>What does setup install?</summary>

| Component | How setup handles it |
| --- | --- |
| MSVC, Windows SDK, CMake and Ninja | Reuses compatible Visual Studio 2022 or newer C++ tools. Downloads Microsoft Build Tools if needed. |
| Visual C++ x64 runtime | Checks against the selected compiler toolset and runs Microsoft's redistributable installer if needed. |
| ONNX Runtime, DirectML, models, font and input libraries | Builds or copies the files included in the project. |
| Interception | Offers a separate driver installation for mouse output. |

The standard build uses DirectML and KeyAuth. It requires no Python, Git, CUDA or TensorRT installation. Gamepad mode requires a separate ViGEmBus installation. Pi Mouse requires configured hardware and the scripts from [pi/uamouse](pi/uamouse).

</details>

## First session

1. **Choose the screen.** Open **Setup → Input → Display** and select the monitor you want to capture. Switching monitors restarts capture.
2. **Check the picture.** In **Visual → Debug**, enable **FOV debug window** and **Debug annotations**. The square preview shows the exact area being analyzed. Move something on the selected screen to confirm the preview updates.
3. **Check input.** For mouse assistance, select **Interception** under **Setup → Input**. With the pointer away from the screen edge, select **Test +50px**. The pointer should move right. You can skip this step for visual assistance alone.
4. **Try Hold mode.** Under **Aim → General**, choose **Hold**. The default binding is **Shift**. Click the binding to change it. Turn on **Aim Assist** with **F2**, then hold the bound key to assist and release it to stop. **Auto** assists whenever a target is confirmed while Aim Assist is on.
5. **Save your settings.** Select **Setup → App → Save**. The app also saves on normal exit.

## Controls

| Control | Effect |
| --- | --- |
| **Insert** | Shows or hides the panel. Assistance can stay active while hidden. |
| **F2** | Toggles Aim Assist after unlocking. Check the status on the Aim page. |
| **Visual → Overlay** | Controls the field-of-view circle, target boxes and markers. |
| **Visual → Crosshair** | Adjusts the crosshair with a live preview. |
| **Visual → Performance** | Sets VSync and the frame-rate limit. |

If movement overshoots, lower **Response speed** or increase **Target damp**. Change one setting at a time. For visual feedback only, leave **Aim Assist** and **Trigger** off.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Setup reports a missing source file | Extract the full project again. A standalone copy of the batch file cannot build the app. |
| Build tools are missing after setup | In Visual Studio Installer, select **Desktop development with C++**, the x64 tools, CMake tools and a Windows SDK. Then rerun setup. |
| Build fails while linking | Close any running copy of Universe AI and retry. Check the first compiler or linker error above the failure message. |
| A model or DLL is missing | Close the app and rename `build\install` to `build\install-backup`. Rerun setup and restore your saved configuration if needed. |
| Preview shows the wrong screen | Check **Setup → Input → Display**. Look at **Setup → Engine** and **Setup → Model** for capture and inference status. |
| Mouse input is offline | Restart after driver installation. Open **Setup → Input** and review the status. **Check / Repair** can request administrator access to install the driver. |
| FPS is below the configured limit | The limit is a ceiling. A static desktop may produce very few new frames. Compare fresh frames with inference capacity while the screen changes. |

Settings are in `build\install\config.json`. For startup or capture errors, check `build\install\logs\ua.log`.

## Developer notes

Run `install.bat --build-only` to check prerequisites, compile the x64 Release target and verify runtime files without prompting for Interception or launching the app.

The capture pipeline uses DXGI Desktop Duplication. The ONNX model takes normalized RGB input shaped `[1, 3, 640, 640]` and returns `[1, 300, 6]` with box coordinates, confidence and class. The standard build includes FP16 and FP32 models.

- [Build configuration](CMakeLists.txt) contains the backend options and runtime copy steps.
- [Pipeline](src/pipeline) connects [capture](src/capture), [inference](src/inference) and [vision processing](src/vision).
- [Smoke tests](tests) are available in a separate CMake build with `UA_BUILD_TESTS=ON`.

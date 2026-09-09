# Universe AI
Helps players with cerebral palsy.
Real-time object detection vision assist with a compact Dear ImGui overlay.
Capture -> ONNX Runtime (or TensorRT) inference -> YOLO end-to-end decode ->
smooth mouse moves via the Interception driver, with an opt-in debug preview.

## Features

- **Capture** — DXGI Desktop Duplication of one square FOV centered on the
  display (or on an explicitly named game window)
  (OBS-style `GameCapture` wrapper keeps the same API if you swap in an
  OBS hook back end later).
- **Inference** — ONNX Runtime DirectML on Windows by default, using the active
  GPU with an optimized multi-core CPU fallback. TensorRT remains optional
  (`-DUA_USE_TENSORRT=ON` + TensorRT SDK).
- **Model** — YOLO end-to-end NMS model: `reference-best.fp16.onnx`
  ([1,3,640,640] -> [1,300,6] `[x1,y1,x2,y2,conf,class]`) with normalized
  0..1 RGB input. DirectML prefers the supplied FP16 graph and automatically
  falls back to `reference-best.onnx` when FP16 is unavailable.
- **Aim Assist** — FOV circle target picking (closest to crosshair), clearly
  separated Head/Chest/Body aim zones with direct ±150 px X/Y offsets,
  extended speed/damp ranges,
  overshoot dampening, EMA smoothing, deadzone, four-frame confirmation, and
  Auto Assist or bindable Hold to Assist modes.
- **UI** — compact, borderless, always-on-top control overlay with animated
  hide/show (`Insert`), a prominent live tracking state, and config persistence.
- **Debug preview** — opt-in standalone square window matching the exact FOV;
  capture display is off by default, shows measured capture/AI FPS, and is
  never embedded in the control UI.
- **Performance** — independent VSync and optional 30–1000 software FPS cap,
  live FOV resizing without model reloads, DirectML GPU inference, recycled
  capture buffers, and optional fast direct-CHW preprocessing.
- **On-screen visuals** — click-through FOV circle, target boxes, head markers,
  and locked-target tracer. UI windows are excluded from capture so the model
  cannot detect its own overlays.

## Layout

```
src/
  core/       config, logger, timer, detection (+NMS), Frame
  capture/    ICaptureSource, DxgiCapture, GameCapture wrapper, factory
  vision/     preprocess (letterbox+CHW), postprocess ([1,300,6] decode), overlay+PNG
  inference/  IInferenceEngine, OnnxEngine, TensorRtEngine, factory
  input/      IInput, InterceptionInput (runtime LoadLibrary of interception.dll)
  aim/        AimController (target pick + move math)
  pipeline/   VisionPipeline (capture + inference threads, handoffs)
  gui/        App (Win32+D3D11+ImGui shell), ui (control panel), imgui backends
third_party/
  onnxruntime/   include/ lib/ bin/  (NuGet Microsoft.ML.OnnxRuntime 1.28.0)
  imgui/         Dear ImGui 1.93.0 WIP
  interception/  interception.h + interception.dll
  nlohmann/      json.hpp (v3.11.3)
  models/        best.onnx (FP32), best.engine, best.fp16.onnx, best.pt
```

## Prerequisites

- Visual Studio 2026 Community with Desktop C++ workload
  (adjust `VCDIR` in `scripts\build.bat` if installed elsewhere).
- Interception driver installed for mouse moves:
  run `refrence\installers\install-interception.exe` once as admin.
  Without it the app still runs; aim moves are disabled.

## Build

```bat
scripts\build.bat release
```

Output: `build\UniverseAi.exe` + `onnxruntime.dll`, `interception.dll`,
`best.onnx`, `best.engine` copied next to the exe automatically.

## Release package

```bat
scripts\package_release.bat
```

Builds Release, runs both smoke tests, stages an audited allowlist into
`dist\UniverseAi\` (+ `dist\UniverseAi.zip`), then proves the staged files
load the production model and infer on DirectML. The dev `build\` tree is
never distributed. Developer tests can be skipped at configure time with
`-DUA_BUILD_TESTS=OFF`. End users need the
[Microsoft Visual C++ Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist)
(x64) alongside the package.

## Run

```
build\UniverseAi.exe
```

- Capture uses the center of the selected display by default. Pick the display
  in SETUP -> Display (switching restarts the capture pipeline).
- Tracking and the FOV debug window start off for safety. Use `Insert` to hide
  or reopen the control overlay.
- The maximum FPS setting is a ceiling rather than a guarantee. `SCREEN` and
  `AI` count fresh frames supplied by Desktop Duplication, while `CAPACITY`
  reports the measured preprocessing/inference throughput. A 60 Hz desktop
  cannot provide 240 distinct screen frames even when model capacity exceeds
  240 FPS.
- Config is saved to `config.json` next to the exe (also via File menu /
  Save Configuration button).
- Logs go to `logs\ua.log` next to the exe.

## Notes

- The shipped `reference-best.onnx` is the FP32 conversion of the exact
  `refrence/best.fp16.onnx` model
  (done in `third_party\downloads\fix_fp16.py`) so the CPU ONNX Runtime
  build can run it. Preprocessing supplies normalized RGB float input in 0..1
  and startup validates the model contract as `[1,3,640,640] -> [1,300,6]`.
- TensorRT: set `backend=tensorrt` in config and provide `best.engine`
  built from the same model.
- `third_party\models\best.fp16.onnx` and `best.pt` are the originals;
  they are not copied to the build output.

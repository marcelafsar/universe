#include "inference/engine_factory.h"

#include "inference/onnx_engine.h"
#include "inference/tensorrt_engine.h"
#include "core/logger.h"

#include <filesystem>
#include <windows.h>

namespace ua
{

namespace
{

std::string resolveAsset(const std::string& configured)
{
    const std::filesystem::path path(configured);
    if (path.is_absolute() && std::filesystem::exists(path))
        return path.string();
    if (std::filesystem::exists(path))
        return std::filesystem::absolute(path).string();

    wchar_t modulePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    const auto besideExe = std::filesystem::path(modulePath).parent_path() / path;
    return besideExe.string();
}

} // namespace

std::unique_ptr<IInferenceEngine> createEngine(const Settings& settings)
{
    if (settings.backend == "tensorrt")
    {
        auto engine = std::make_unique<TensorRtEngine>();
        if (engine->loadModel(resolveAsset(settings.enginePath)))
            return engine;
        Logger::warn("TensorRT engine failed to load - falling back to ONNX Runtime");
    }

    auto loadOnnx = [](const std::string& path) -> std::unique_ptr<IInferenceEngine>
    {
        auto candidate = std::make_unique<OnnxEngine>();
        if (candidate->loadModel(resolveAsset(path)))
            return candidate;
        return nullptr;
    };

    if (auto configured = loadOnnx(settings.modelPath))
        return configured;

    // A missing or incompatible imported model must not strand the user with
    // no AI. Restore the bundled FP16 default, then its validated FP32
    // fallback if the active adapter cannot execute FP16.
    if (settings.modelPath != "reference-best.fp16.onnx")
    {
        Logger::warn("Custom ONNX model failed; restoring bundled FP16 model");
        if (auto defaultFp16 = loadOnnx("reference-best.fp16.onnx"))
            return defaultFp16;
    }

    Logger::warn("FP16 model unavailable; trying reference-best.onnx FP32 fallback");
    if (auto defaultFp32 = loadOnnx("reference-best.onnx"))
        return defaultFp32;

    Logger::error("No inference backend loaded");
    return nullptr;
}

} // namespace ua

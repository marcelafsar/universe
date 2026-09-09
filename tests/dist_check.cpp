// Developer-only distribution check: proves the staged release files can
// actually load the production model and run one inference on the normal
// user backend (DirectML when available). NOT distributed.
//
// Usage: dist_check.exe [modelPath]
// Runs with the release directory as the working directory so relative
// asset resolution matches the real application.
#include "inference/onnx_engine.h"

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    const std::string model = argc > 1 ? argv[1] : "reference-best.fp16.onnx";

    ua::OnnxEngine engine;
    if (!engine.loadModel(model))
    {
        std::printf("dist_check: FAILED to load %s\n", model.c_str());
        return 1;
    }
    std::printf("dist_check: loaded %s via %s (%dx%d)\n", model.c_str(),
                engine.name().c_str(), engine.inputWidth(), engine.inputHeight());

    ua::TensorBuffer input;
    input.width = engine.inputWidth();
    input.height = engine.inputHeight();
    input.channels = 3;
    input.data.assign(static_cast<size_t>(input.width) * input.height * 3, 0.5f);
    input.scale = 1.0f;
    input.srcWidth = input.width;
    input.srcHeight = input.height;

    std::vector<float> output;
    if (!engine.infer(input, output))
    {
        std::printf("dist_check: FAILED inference\n");
        return 1;
    }
    std::printf("dist_check: inference ok, %zu floats via %s\n",
                output.size(), engine.name().c_str());

    // Production contract: end-to-end NMS output [1,300,6] on the GPU path.
    const bool shapeOk = output.size() == 300 * 6;
    const bool gpuOk = engine.name().find("dml") != std::string::npos ||
                       engine.name().find("DML") != std::string::npos ||
                       engine.name().find("directml") != std::string::npos ||
                       engine.name().find("DirectML") != std::string::npos ||
                       engine.name().find("gpu") != std::string::npos ||
                       engine.name().find("GPU") != std::string::npos;
    if (!shapeOk)
    {
        std::printf("dist_check: UNEXPECTED output shape (want 1800)\n");
        return 1;
    }
    if (!gpuOk)
        std::printf("dist_check: WARNING provider is '%s' (expected DirectML path)\n",
                    engine.name().c_str());
    std::printf("dist_check: PASS\n");
    return gpuOk ? 0 : 2;
}

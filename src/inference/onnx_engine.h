#pragma once

#include "inference/iengine.h"

#include <onnxruntime_cxx_api.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ua
{

// ONNX Runtime backend. Runs best.onnx on CPU by default; if the project was
// built with UA_USE_CUDA_EP=ON and a CUDA-capable onnxruntime is installed,
// the CUDA execution provider is requested first.
class OnnxEngine : public IInferenceEngine
{
public:
    OnnxEngine() = default;
    ~OnnxEngine() override = default;

    bool loadModel(const std::string& path) override;
    bool infer(const TensorBuffer& input, std::vector<float>& output) override;

    int inputWidth() const override { return m_inputW; }
    int inputHeight() const override { return m_inputH; }
    std::string name() const override { return m_providerName; }
    bool isLoaded() const override { return m_session != nullptr; }

private:
    std::unique_ptr<Ort::Env> m_env;
    std::unique_ptr<Ort::Session> m_session;
    std::vector<const char*> m_inputNames;
    std::vector<const char*> m_outputNames;
    std::vector<std::string> m_inputNameStorage;
    std::vector<std::string> m_outputNameStorage;
    std::vector<std::vector<int64_t>> m_inputShapes;
    int m_inputW = 640;
    int m_inputH = 640;
    std::string m_providerName = "onnxruntime-cpu";
    std::mutex m_mutex;
};

} // namespace ua

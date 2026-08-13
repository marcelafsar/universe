#pragma once

#include "inference/iengine.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ua
{

#ifdef UA_HAVE_TENSORRT
namespace trt
{
class EngineImpl;
}
#endif

// TensorRT backend. Loads a serialized .engine file (e.g. best.engine).
// Only compiled when the TensorRT SDK is available (UA_USE_TENSORRT=ON).
// The engine file must have been built for the exact same TensorRT version.
class TensorRtEngine : public IInferenceEngine
{
public:
    TensorRtEngine();
    ~TensorRtEngine() override;

    bool loadModel(const std::string& path) override;
    bool infer(const TensorBuffer& input, std::vector<float>& output) override;

    int inputWidth() const override;
    int inputHeight() const override;
    std::string name() const override { return "tensorrt"; }
    bool isLoaded() const override;

private:
#ifdef UA_HAVE_TENSORRT
    std::unique_ptr<trt::EngineImpl> m_impl;
#endif
    mutable std::mutex m_mutex;
    int m_inputW = 640;
    int m_inputH = 640;
    bool m_loaded = false;
};

} // namespace ua

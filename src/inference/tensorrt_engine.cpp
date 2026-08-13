#include "inference/tensorrt_engine.h"

#include "core/logger.h"

#ifdef UA_HAVE_TENSORRT

#include <NvInfer.h>
#include <cuda_runtime_api.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <sstream>

namespace ua
{
namespace trt
{

class LoggerImpl : public nvinfer1::ILogger
{
public:
    void log(Severity severity, const char* msg) noexcept override
    {
        if (severity <= Severity::kWARNING)
            ua::Logger::info(std::string("[TRT] ") + msg);
    }
};

class EngineImpl
{
public:
    ~EngineImpl()
    {
        if (m_context) m_context->destroy();
        if (m_engine) m_engine->destroy();
        if (m_runtime) m_runtime->destroy();
        for (void* p : m_buffers) if (p) cudaFree(p);
        for (auto* h : m_hostBuffers) if (h) delete[] h;
    }

    bool load(const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            ua::Logger::error("TRT: cannot open engine file " + path);
            return false;
        }
        std::vector<char> blob((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (blob.empty())
            return false;

        m_runtime = nvinfer1::createInferRuntime(s_logger);
        if (!m_runtime)
            return false;

        m_engine = m_runtime->deserializeCudaEngine(blob.data(), blob.size());
        if (!m_engine)
        {
            ua::Logger::error("TRT: deserializeCudaEngine failed (version mismatch?)");
            return false;
        }

        m_context = m_engine->createExecutionContext();
        if (!m_context)
            return false;

        const int nbBindings = m_engine->getNbBindings();
        for (int i = 0; i < nbBindings; ++i)
        {
            const char* name = m_engine->getBindingName(i);
            const auto dims = m_engine->getBindingDimensions(i);
            const bool isInput = m_engine->bindingIsInput(i);

            size_t vol = 1;
            for (int d = 0; d < dims.nbDims; ++d)
                vol *= dims.d[d];
            // Assume float32 host + GPU buffers (FP16 engines still get
            // float32 outputs after dequant inside the graph).
            const size_t bytes = vol * sizeof(float);

            if (isInput)
            {
                m_inputIndex = i;
                if (dims.nbDims >= 4)
                {
                    m_inputW = dims.d[2];
                    m_inputH = dims.d[3];
                }
            }
            else
            {
                m_outputIndex = i;
                m_outputSize = vol;
            }

            void* gpu = nullptr;
            cudaMalloc(&gpu, bytes);
            m_buffers.push_back(gpu);
            m_bindingNames.push_back(name);
            m_bindingSizes.push_back(vol);
            ua::Logger::info(std::string("TRT binding '") + name + "' " + (isInput ? "input" : "output") +
                             " size=" + std::to_string(vol));
        }
        return true;
    }

    bool infer(const float* inputData, size_t inputCount, float* outputData, size_t outputCount)
    {
        if (!m_context || inputCount > m_bindingSizes[static_cast<size_t>(m_inputIndex)])
            return false;
        if (cudaMemcpy(m_buffers[static_cast<size_t>(m_inputIndex)], inputData,
                       inputCount * sizeof(float), cudaMemcpyHostToDevice) != cudaSuccess)
            return false;

        const bool ok = m_context->enqueueV2(m_buffers.data(), nullptr, nullptr);
        if (!ok)
            return false;

        if (cudaMemcpy(outputData, m_buffers[static_cast<size_t>(m_outputIndex)],
                       outputCount * sizeof(float), cudaMemcpyDeviceToHost) != cudaSuccess)
            return false;
        return true;
    }

    int inputW() const { return m_inputW; }
    int inputH() const { return m_inputH; }
    size_t outputSize() const { return m_outputSize; }

private:
    static LoggerImpl s_logger;
    nvinfer1::IRuntime* m_runtime = nullptr;
    nvinfer1::ICudaEngine* m_engine = nullptr;
    nvinfer1::IExecutionContext* m_context = nullptr;
    std::vector<void*> m_buffers;
    std::vector<float*> m_hostBuffers;
    std::vector<std::string> m_bindingNames;
    std::vector<size_t> m_bindingSizes;
    int m_inputIndex = -1;
    int m_outputIndex = -1;
    size_t m_outputSize = 0;
    int m_inputW = 640;
    int m_inputH = 640;
};

LoggerImpl EngineImpl::s_logger;

} // namespace trt

TensorRtEngine::TensorRtEngine() = default;
TensorRtEngine::~TensorRtEngine() = default;

bool TensorRtEngine::loadModel(const std::string& path)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_impl = std::make_unique<trt::EngineImpl>();
    if (!m_impl->load(path))
    {
        m_impl.reset();
        m_loaded = false;
        return false;
    }
    m_inputW = m_impl->inputW();
    m_inputH = m_impl->inputH();
    m_loaded = true;
    ua::Logger::info("TensorRT engine loaded: " + path);
    return true;
}

bool TensorRtEngine::infer(const TensorBuffer& input, std::vector<float>& output)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_impl)
        return false;
    output.resize(m_impl->outputSize());
    return m_impl->infer(input.data.data(), input.data.size(), output.data(), output.size());
}

int TensorRtEngine::inputWidth() const { return m_inputW; }
int TensorRtEngine::inputHeight() const { return m_inputH; }
bool TensorRtEngine::isLoaded() const { return m_loaded; }

} // namespace ua

#else // UA_HAVE_TENSORRT

namespace ua
{
TensorRtEngine::TensorRtEngine() = default;
TensorRtEngine::~TensorRtEngine() = default;

bool TensorRtEngine::loadModel(const std::string&)
{
    Logger::error("TensorRT support not compiled in (UA_USE_TENSORRT=OFF)");
    return false;
}

bool TensorRtEngine::infer(const TensorBuffer&, std::vector<float>&) { return false; }
int TensorRtEngine::inputWidth() const { return 640; }
int TensorRtEngine::inputHeight() const { return 640; }
bool TensorRtEngine::isLoaded() const { return false; }
} // namespace ua

#endif

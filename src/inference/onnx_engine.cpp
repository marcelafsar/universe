#include "inference/onnx_engine.h"

#include "core/logger.h"

#include <onnxruntime_cxx_api.h>
#ifdef UA_ORT_DIRECTML
#include <dml_provider_factory.h>
#endif
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <numeric>
#include <thread>

namespace ua
{

bool OnnxEngine::loadModel(const std::string& path)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    try
    {
        m_env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "ua-onnx");
        Ort::SessionOptions sessionOptions;
        sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const unsigned logicalThreads = std::max(1u, std::thread::hardware_concurrency());
        sessionOptions.SetIntraOpNumThreads(static_cast<int>(std::clamp(logicalThreads / 2, 4u, 12u)));
        sessionOptions.SetInterOpNumThreads(1);

#ifdef UA_ORT_DIRECTML
        // DirectML executes the graph on the highest-priority Windows GPU.
        // Its EP requires sequential execution and disabled memory patterns.
        sessionOptions.DisableMemPattern();
        sessionOptions.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
        try
        {
            Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(sessionOptions, 0));
            m_providerName = "directml-gpu";
        }
        catch (const Ort::Exception& e)
        {
            m_providerName = "onnxruntime-cpu";
            Logger::warn(std::string("DirectML unavailable; using optimized CPU inference: ") + e.what());
        }
#endif

        // TODO: request CUDA EP before CPU when built with UA_ORT_CUDA_EP.
        // Requires an onnxruntime-gpu build; see README.

        m_session = std::make_unique<Ort::Session>(*m_env, std::filesystem::path(path).wstring().c_str(), sessionOptions);

        Ort::AllocatorWithDefaultOptions allocator;

        const size_t inputCount = m_session->GetInputCount();
        const size_t outputCount = m_session->GetOutputCount();
        if (inputCount != 1 || outputCount != 1)
        {
            Logger::error("onnx model must have exactly 1 input and 1 output");
            m_session.reset();
            return false;
        }

        // Input name + shape.
        auto inputName = m_session->GetInputNameAllocated(0, allocator);
        m_inputNameStorage.push_back(inputName.get());
        m_inputNames.push_back(m_inputNameStorage.back().c_str());

        Ort::TypeInfo inputTypeInfo = m_session->GetInputTypeInfo(0);
        auto inputTensorInfo = inputTypeInfo.GetTensorTypeAndShapeInfo();
        auto inputShape = inputTensorInfo.GetShape();
        m_inputShapes.push_back(inputShape);

        if (inputTensorInfo.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
            inputShape.size() != 4 || inputShape[1] != 3)
        {
            Logger::error("Reference ONNX input must be float32 NCHW with 3 channels");
            m_session.reset();
            return false;
        }

        if (inputShape.size() == 4)
        {
            m_inputH = static_cast<int>(inputShape[2]);
            m_inputW = static_cast<int>(inputShape[3]);
        }
        else
        {
            Logger::warn("Unexpected input rank " + std::to_string(inputShape.size()) + " - assuming 640x640");
            m_inputW = m_inputH = 640;
        }

        // Output name.
        auto outputName = m_session->GetOutputNameAllocated(0, allocator);
        m_outputNameStorage.push_back(outputName.get());
        m_outputNames.push_back(m_outputNameStorage.back().c_str());

        auto outputTensorInfo = m_session->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto outputShape = outputTensorInfo.GetShape();
        if (outputTensorInfo.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
            outputShape.size() != 3 || outputShape[2] != 6)
        {
            Logger::error("Reference ONNX output must be float32 [1,N,6] xyxy/conf/class");
            m_session.reset();
            return false;
        }

        const auto resolvedPath = std::filesystem::absolute(path);
        Logger::info("Reference ONNX loaded with " + m_providerName + ": " + resolvedPath.string() +
                     " input=1x3x" + std::to_string(m_inputH) + "x" + std::to_string(m_inputW) +
                     " output=1x" + std::to_string(outputShape[1]) + "x6" +
                     " bytes=" + std::to_string(std::filesystem::file_size(resolvedPath)));
        return true;
    }
    catch (const Ort::Exception& e)
    {
        Logger::error(std::string("ONNX Runtime load failed: ") + e.what());
        m_session.reset();
        return false;
    }
}

bool OnnxEngine::infer(const TensorBuffer& input, std::vector<float>& output)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_session)
        return false;

    try
    {
        // Build tensor from CHW float data. Shape [1, C, H, W].
        const std::vector<int64_t> shape{ 1, input.channels, input.height, input.width };
        Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
            memInfo,
            const_cast<float*>(input.data.data()),
            input.data.size(),
            shape.data(),
            shape.size());

        auto result = m_session->Run(Ort::RunOptions{ nullptr },
                                     m_inputNames.data(),
                                     &inputTensor,
                                     1,
                                     m_outputNames.data(),
                                     1);

        Ort::Value& out = result[0];
        auto typeInfo = out.GetTensorTypeAndShapeInfo();
        const size_t count = static_cast<size_t>(typeInfo.GetElementCount());
        output.resize(count);
        std::memcpy(output.data(), out.GetTensorData<float>(), count * sizeof(float));
        return true;
    }
    catch (const Ort::Exception& e)
    {
        Logger::error(std::string("ONNX Runtime infer failed: ") + e.what());
        return false;
    }
}

} // namespace ua

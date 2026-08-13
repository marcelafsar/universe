#pragma once

#include "core/detection.h"
#include "vision/preprocess.h"

#include <memory>
#include <string>
#include <vector>

namespace ua
{

class IInferenceEngine
{
public:
    virtual ~IInferenceEngine() = default;

    // Loads a model/engine file. Returns false on failure.
    virtual bool loadModel(const std::string& path) = 0;

    // Runs inference on the preprocessed input; returns raw output tensor.
    // `output` receives the flattened raw output (e.g. 300*6 floats).
    virtual bool infer(const TensorBuffer& input, std::vector<float>& output) = 0;

    // Static metadata (some engines know these after load).
    virtual int inputWidth() const = 0;
    virtual int inputHeight() const = 0;
    virtual std::string name() const = 0;
    virtual bool isLoaded() const = 0;
};

} // namespace ua

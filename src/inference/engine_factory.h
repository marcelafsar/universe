#pragma once

#include "inference/iengine.h"
#include "core/config.h"

#include <memory>

namespace ua
{

// Creates the inference engine selected in settings.
//   "tensorrt" -> TensorRtEngine (falls back to onnx if unavailable)
//   "onnx"     -> OnnxEngine
std::unique_ptr<IInferenceEngine> createEngine(const Settings& settings);

} // namespace ua

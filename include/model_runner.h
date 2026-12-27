#ifndef NANOMIND_MODEL_RUNNER_H
#define NANOMIND_MODEL_RUNNER_H

#include "model_loader.h"
#include "quantization.h"
#include "tensor.h"
#include "transformer.h"

#include <map>
#include <string>
#include <vector>
#include <utility>
#include <cstddef>

namespace nm {

class ModelRunnerState {
public:
    ModelRunnerState();

    void reset();

    size_t processed_tokens() const;

    bool initialized() const;

private:
    friend class ModelRunner;

    std::vector<KVCache> caches_;
    std::vector<float> attention_scores_;
    std::vector<float> attention_probabilities_;
    size_t processed_tokens_;
    ModelConfig config_;
    bool initialized_;
};

class ModelRunner {
public:
    ModelRunner();

    bool load(
        const std::string& path,
        std::string* error = nullptr
    );

    bool initialize(
        const ModelConfig& config,
        const std::vector<ModelTensor>& tensors,
        std::string* error = nullptr
    );

    bool load_quantized(
        const std::string& path,
        std::string* error = nullptr
    );

    bool initialize_quantized(
        const ModelConfig& config,
        const std::vector<ModelTensor>& float_tensors,
        const std::vector<std::pair<std::string, QuantizedTensor>>& quantized_tensors,
        std::string* error = nullptr
    );

    bool forward(
        const std::vector<int>& context,
        std::vector<float>& logits,
        std::string* error = nullptr
    ) const;

    bool create_state(
        ModelRunnerState& state,
        std::string* error = nullptr
    ) const;

    bool forward_cached(
        const std::vector<int>& new_tokens,
        ModelRunnerState& state,
        std::vector<float>& logits,
        std::string* error = nullptr
    ) const;

    bool ready() const;

    const ModelConfig& config() const;

    bool configure_architecture(
        double rope_theta,
        float rms_norm_epsilon,
        uint32_t rope_layout,
        std::string* error = nullptr
    );

    std::string model_type() const;

private:
    ModelConfig config_;
    std::map<std::string, Tensor> tensors_;
    std::map<std::string, QuantizedTensor> quantized_tensors_;
    bool ready_;

    const Tensor& weight(const std::string& name) const;
};

} // namespace nm

#endif

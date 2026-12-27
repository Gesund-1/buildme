#ifndef NANOMIND_MODEL_LOADER_H
#define NANOMIND_MODEL_LOADER_H

#include "tensor.h"
#include "quantization.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nm {

struct ModelConfig {
    uint32_t vocab_size = 0;
    uint32_t hidden_size = 0;
    uint32_t num_layers = 0;
    uint32_t num_heads = 0;
    uint32_t num_kv_heads = 0;
    uint32_t intermediate_size = 0;
    uint32_t context_length = 0;

    double rope_theta = 10000.0;
    float rms_norm_epsilon = 1e-5f;
    uint32_t rope_layout = 0;
};

struct ModelTensor {
    std::string name;
    Tensor value;

    ModelTensor(
        const std::string& tensor_name,
        const Tensor& tensor_value
    );
};

struct ModelQuantizedTensor {
    std::string name;
    QuantizedTensor value;

    ModelQuantizedTensor(
        const std::string& tensor_name,
        const QuantizedTensor& tensor_value
    );
};

class ModelLoader {
public:
    static bool save(
        const std::string& path,
        const ModelConfig& config,
        const std::vector<ModelTensor>& tensors,
        std::string* error = nullptr
    );

    static bool load(
        const std::string& path,
        ModelConfig& config,
        std::vector<ModelTensor>& tensors,
        std::string* error = nullptr
    );

    static bool quantize_tensors(
        const std::vector<ModelTensor>& source,
        uint8_t bits,
        std::vector<ModelTensor>& float_tensors,
        std::vector<ModelQuantizedTensor>& quantized_tensors,
        std::string* error = nullptr
    );

    static bool save_quantized(
        const std::string& path,
        const ModelConfig& config,
        const std::vector<ModelTensor>& float_tensors,
        const std::vector<ModelQuantizedTensor>& quantized_tensors,
        std::string* error = nullptr
    );

    static bool load_quantized(
        const std::string& path,
        ModelConfig& config,
        std::vector<ModelTensor>& float_tensors,
        std::vector<ModelQuantizedTensor>& quantized_tensors,
        std::string* error = nullptr
    );

    static bool validate_config(
        const ModelConfig& config,
        std::string* error = nullptr
    );
};

}

#endif

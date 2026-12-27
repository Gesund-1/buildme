#include "llama_importer.h"

#include "model_loader.h"
#include "model_runner.h"
#include "safetensors_reader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace nm {
namespace {

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

bool read_text_file(
    const std::string& path,
    std::string& output,
    std::string* error
) {
    std::ifstream file(path, std::ios::binary);

    if (!file) {
        set_error(error, "Cannot open config.json");
        return false;
    }

    std::ostringstream stream;
    stream << file.rdbuf();

    if (!file.good() && !file.eof()) {
        set_error(error, "Cannot read config.json");
        return false;
    }

    output = stream.str();

    if (output.empty() || output.size() > 16ULL * 1024ULL * 1024ULL) {
        set_error(error, "Invalid config.json size");
        return false;
    }

    return true;
}

bool json_number(
    const std::string& json,
    const std::string& key,
    double& value
) {
    const std::regex pattern(
        "\"" + key +
        "\"\\s*:\\s*(-?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?)"
    );

    std::smatch match;

    if (!std::regex_search(json, match, pattern)) {
        return false;
    }

    try {
        size_t used = 0;
        value = std::stod(match[1].str(), &used);
        return used == match[1].str().size() && std::isfinite(value);
    } catch (...) {
        return false;
    }
}

bool json_boolean(
    const std::string& json,
    const std::string& key,
    bool fallback
) {
    const std::regex pattern(
        "\"" + key + "\"\\s*:\\s*(true|false)"
    );

    std::smatch match;

    if (!std::regex_search(json, match, pattern)) {
        return fallback;
    }

    return match[1].str() == "true";
}

bool read_u32(
    const std::string& json,
    const std::string& key,
    uint32_t& output,
    std::string* error
) {
    double value = 0.0;

    if (!json_number(json, key, value) ||
        value < 1.0 ||
        value > static_cast<double>(
            std::numeric_limits<uint32_t>::max()
        ) ||
        std::floor(value) != value) {
        set_error(error, "Missing or invalid config field: " + key);
        return false;
    }

    output = static_cast<uint32_t>(value);
    return true;
}

uint16_t read_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(
        static_cast<uint16_t>(p[0]) |
        (static_cast<uint16_t>(p[1]) << 8)
    );
}

uint32_t read_u32_le(const uint8_t* p) {
    return
        static_cast<uint32_t>(p[0]) |
        (static_cast<uint32_t>(p[1]) << 8) |
        (static_cast<uint32_t>(p[2]) << 16) |
        (static_cast<uint32_t>(p[3]) << 24);
}

float half_to_float(uint16_t value) {
    const uint32_t sign =
        static_cast<uint32_t>(value & 0x8000U) << 16;

    uint32_t exponent = (value >> 10) & 0x1FU;
    uint32_t mantissa = value & 0x03FFU;
    uint32_t bits = 0;

    if (exponent == 0) {
        if (mantissa == 0) {
            bits = sign;
        } else {
            int shift = 0;

            while ((mantissa & 0x0400U) == 0) {
                mantissa <<= 1;
                ++shift;
            }

            mantissa &= 0x03FFU;

            const uint32_t adjusted =
                static_cast<uint32_t>(127 - 15 - shift + 1);

            bits = sign |
                (adjusted << 23) |
                (mantissa << 13);
        }
    } else if (exponent == 31) {
        bits = sign | 0x7F800000U | (mantissa << 13);
    } else {
        exponent = exponent + (127 - 15);

        bits = sign |
            (exponent << 23) |
            (mantissa << 13);
    }

    float result = 0.0f;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

bool decode_tensor(
    const SafeTensorInfo& info,
    const std::vector<uint8_t>& bytes,
    std::vector<float>& values,
    std::string* error
) {
    uint64_t elements = 1;

    for (size_t dimension : info.shape) {
        if (dimension != 0 &&
            elements >
                std::numeric_limits<uint64_t>::max() / dimension) {
            set_error(error, "Tensor element count overflow: " + info.name);
            return false;
        }

        elements *= dimension;
    }

    if (elements > std::numeric_limits<size_t>::max()) {
        set_error(error, "Tensor is too large: " + info.name);
        return false;
    }

    values.resize(static_cast<size_t>(elements));

    size_t expected_bytes = 0;

    if (info.dtype == "F32") {
        if (elements > std::numeric_limits<size_t>::max() / 4) {
            set_error(error, "F32 tensor size overflow");
            return false;
        }
        expected_bytes = static_cast<size_t>(elements) * 4;
    } else if (info.dtype == "F16" || info.dtype == "BF16") {
        if (elements > std::numeric_limits<size_t>::max() / 2) {
            set_error(error, "16-bit tensor size overflow");
            return false;
        }
        expected_bytes = static_cast<size_t>(elements) * 2;
    } else {
        set_error(error, "Unsupported model dtype: " + info.dtype);
        return false;
    }

    if (bytes.size() != expected_bytes) {
        set_error(error, "Tensor byte count mismatch: " + info.name);
        return false;
    }

    for (size_t i = 0; i < values.size(); ++i) {
        float value = 0.0f;

        if (info.dtype == "F32") {
            uint32_t bits = read_u32_le(bytes.data() + i * 4);
            std::memcpy(&value, &bits, sizeof(value));
        } else if (info.dtype == "F16") {
            value = half_to_float(
                read_u16_le(bytes.data() + i * 2)
            );
        } else {
            const uint32_t bits =
                static_cast<uint32_t>(
                    read_u16_le(bytes.data() + i * 2)
                ) << 16;

            std::memcpy(&value, &bits, sizeof(value));
        }

        if (!std::isfinite(value)) {
            set_error(
                error,
                "Non-finite value in tensor: " + info.name
            );
            return false;
        }

        values[i] = value;
    }

    return true;
}

bool load_tensor(
    const SafetensorsReader& reader,
    const std::string& source_name,
    const std::string& target_name,
    const std::vector<size_t>& expected_source_shape,
    bool transpose,
    std::vector<ModelTensor>& output,
    std::string* error
) {
    SafeTensorInfo info;

    if (!reader.tensor_info(source_name, info)) {
        set_error(error, "Missing required HF tensor: " + source_name);
        return false;
    }

    if (info.shape != expected_source_shape) {
        set_error(error, "Unexpected source tensor shape: " + source_name);
        return false;
    }

    std::vector<uint8_t> bytes;

    if (!reader.read_tensor_bytes(source_name, bytes, error)) {
        return false;
    }

    std::vector<float> values;

    if (!decode_tensor(info, bytes, values, error)) {
        return false;
    }

    std::vector<size_t> target_shape = info.shape;

    if (transpose) {
        if (target_shape.size() != 2) {
            set_error(error, "Only rank-2 tensors can be transposed");
            return false;
        }

        const size_t rows = target_shape[0];
        const size_t columns = target_shape[1];

        std::vector<float> transposed(values.size());

        for (size_t row = 0; row < rows; ++row) {
            for (size_t column = 0; column < columns; ++column) {
                transposed[column * rows + row] =
                    values[row * columns + column];
            }
        }

        values.swap(transposed);
        target_shape = {columns, rows};
    }

    output.emplace_back(
        target_name,
        Tensor(target_shape, values)
    );

    return true;
}

bool load_config(
    const std::string& path,
    ModelConfig& config,
    std::string* error
) {
    std::string json;

    if (!read_text_file(path, json, error)) {
        return false;
    }

    if (!read_u32(json, "vocab_size", config.vocab_size, error) ||
        !read_u32(json, "hidden_size", config.hidden_size, error) ||
        !read_u32(json, "num_hidden_layers", config.num_layers, error) ||
        !read_u32(json, "num_attention_heads", config.num_heads, error) ||
        !read_u32(json, "intermediate_size", config.intermediate_size, error) ||
        !read_u32(json, "max_position_embeddings", config.context_length, error)) {
        return false;
    }

    double kv_heads = 0.0;

    if (json_number(json, "num_key_value_heads", kv_heads)) {
        if (kv_heads < 1.0 ||
            kv_heads > config.num_heads ||
            std::floor(kv_heads) != kv_heads) {
            set_error(error, "Invalid num_key_value_heads");
            return false;
        }

        config.num_kv_heads = static_cast<uint32_t>(kv_heads);
    } else {
        config.num_kv_heads = config.num_heads;
    }

    double theta = 10000.0;
    double epsilon = 1e-5;

    if (json_number(json, "rope_theta", theta)) {
        config.rope_theta = theta;
    }

    if (json_number(json, "rms_norm_eps", epsilon)) {
        if (epsilon <= 0.0 ||
            epsilon > std::numeric_limits<float>::max()) {
            set_error(error, "Invalid rms_norm_eps");
            return false;
        }

        config.rms_norm_epsilon = static_cast<float>(epsilon);
    }

    // Hugging Face Llama uses split-half RoPE.
    config.rope_layout = 1;

    return ModelLoader::validate_config(config, error);
}

} // namespace

bool LlamaImporter::import_safetensors(
    const std::string& config_path,
    const std::string& safetensors_path,
    const std::string& output_path,
    std::string* error
) {
    try {
        ModelConfig config;

        if (!load_config(config_path, config, error)) {
            return false;
        }

        SafetensorsReader reader;

        if (!reader.open(safetensors_path, error)) {
            return false;
        }

        std::vector<ModelTensor> tensors;

        if (!load_tensor(
                reader,
                "model.embed_tokens.weight",
                "tok_embeddings.weight",
                {config.vocab_size, config.hidden_size},
                false,
                tensors,
                error)) {
            return false;
        }

        if (!load_tensor(
                reader,
                "model.norm.weight",
                "norm.weight",
                {config.hidden_size},
                false,
                tensors,
                error)) {
            return false;
        }

        for (uint32_t layer = 0; layer < config.num_layers; ++layer) {
            const std::string source =
                "model.layers." + std::to_string(layer) + ".";

            const std::string target =
                "layers." + std::to_string(layer) + ".";

            const size_t head_dim =
                config.hidden_size / config.num_heads;

            const size_t kv_hidden =
                static_cast<size_t>(config.num_kv_heads) * head_dim;

            const std::vector<size_t> hidden_shape = {
                config.hidden_size
            };

            if (!load_tensor(
                    reader,
                    source + "input_layernorm.weight",
                    target + "attention_norm.weight",
                    hidden_shape,
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "self_attn.q_proj.weight",
                    target + "attention.wq.weight",
                    {config.hidden_size, config.hidden_size},
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "self_attn.k_proj.weight",
                    target + "attention.wk.weight",
                    {kv_hidden, config.hidden_size},
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "self_attn.v_proj.weight",
                    target + "attention.wv.weight",
                    {kv_hidden, config.hidden_size},
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "self_attn.o_proj.weight",
                    target + "attention.wo.weight",
                    {config.hidden_size, config.hidden_size},
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "post_attention_layernorm.weight",
                    target + "ffn_norm.weight",
                    hidden_shape,
                    false, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "mlp.gate_proj.weight",
                    target + "feed_forward.w1.weight",
                    {config.intermediate_size, config.hidden_size},
                    true, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "mlp.up_proj.weight",
                    target + "feed_forward.w3.weight",
                    {config.intermediate_size, config.hidden_size},
                    true, tensors, error) ||
                !load_tensor(
                    reader,
                    source + "mlp.down_proj.weight",
                    target + "feed_forward.w2.weight",
                    {config.hidden_size, config.intermediate_size},
                    true, tensors, error)) {
                return false;
            }
        }

        if (reader.has_tensor("lm_head.weight")) {
            if (!load_tensor(
                    reader,
                    "lm_head.weight",
                    "output.weight",
                    {config.vocab_size, config.hidden_size},
                    false,
                    tensors,
                    error)) {
                return false;
            }
        }

        ModelRunner validator;

        if (!validator.initialize(config, tensors, error)) {
            return false;
        }

        if (!ModelLoader::save(output_path, config, tensors, error)) {
            return false;
        }

        ModelConfig verify_config;
        std::vector<ModelTensor> verify_tensors;

        if (!ModelLoader::load(
                output_path,
                verify_config,
                verify_tensors,
                error)) {
            return false;
        }

        ModelRunner verify_runner;

        if (!verify_runner.initialize(
                verify_config,
                verify_tensors,
                error)) {
            return false;
        }

        if (error) {
            error->clear();
        }

        return true;
    } catch (const std::exception& exception) {
        set_error(error, std::string("Llama import exception: ") + exception.what());
        return false;
    } catch (...) {
        set_error(error, "Unknown Llama import error");
        return false;
    }
}

} // namespace nm

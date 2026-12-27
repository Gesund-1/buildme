#include "llama_importer.h"
#include "model_loader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

static const std::string PREFIX = "build-gemind/test_llama_importer_";

static void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

struct FixtureTensor {
    std::string name;
    std::string dtype;
    std::vector<size_t> shape;
    std::vector<float> values;
};

static void append_u16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFF));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
}

static void append_u32(std::vector<uint8_t>& out, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xFF));
    }
}

static uint16_t float_to_half(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));

    const uint32_t sign = (bits >> 16) & 0x8000U;
    int exponent = static_cast<int>((bits >> 23) & 0xFFU) - 127 + 15;
    uint32_t mantissa = bits & 0x7FFFFFU;

    if (exponent <= 0) {
        if (exponent < -10) {
            return static_cast<uint16_t>(sign);
        }

        mantissa |= 0x800000U;
        const unsigned shift = static_cast<unsigned>(14 - exponent);
        uint32_t result = mantissa >> shift;

        if ((mantissa >> (shift - 1)) & 1U) {
            ++result;
        }

        return static_cast<uint16_t>(sign | result);
    }

    if (exponent >= 31) {
        return static_cast<uint16_t>(sign | 0x7C00U);
    }

    uint32_t result =
        sign |
        (static_cast<uint32_t>(exponent) << 10) |
        (mantissa >> 13);

    if (mantissa & 0x1000U) {
        ++result;
    }

    return static_cast<uint16_t>(result);
}

static std::vector<uint8_t> encode_values(
    const std::vector<float>& values,
    const std::string& dtype
) {
    std::vector<uint8_t> bytes;

    for (float value : values) {
        if (dtype == "F32") {
            uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            append_u32(bytes, bits);
        } else if (dtype == "F16") {
            append_u16(bytes, float_to_half(value));
        } else {
            uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            append_u16(bytes, static_cast<uint16_t>(bits >> 16));
        }
    }

    return bytes;
}

static std::string shape_json(const std::vector<size_t>& shape) {
    std::ostringstream out;
    out << "[";

    for (size_t i = 0; i < shape.size(); ++i) {
        if (i) out << ",";
        out << shape[i];
    }

    out << "]";
    return out.str();
}

static std::vector<FixtureTensor> make_tensors(
    const std::string& dtype,
    bool include_output = true
) {
    std::vector<FixtureTensor> tensors;

    auto add = [&](const std::string& name,
                   std::vector<size_t> shape) {
        size_t count = 1;
        for (size_t dimension : shape) {
            count *= dimension;
        }

        std::vector<float> values(count);
        for (size_t i = 0; i < count; ++i) {
            values[i] = static_cast<float>(i + 1);
        }

        tensors.push_back({name, dtype, shape, values});
    };

    add("model.embed_tokens.weight", {4, 4});
    add("model.norm.weight", {4});

    add("model.layers.0.input_layernorm.weight", {4});
    add("model.layers.0.self_attn.q_proj.weight", {4, 4});
    add("model.layers.0.self_attn.k_proj.weight", {2, 4});
    add("model.layers.0.self_attn.v_proj.weight", {2, 4});
    add("model.layers.0.self_attn.o_proj.weight", {4, 4});
    add("model.layers.0.post_attention_layernorm.weight", {4});

    add("model.layers.0.mlp.gate_proj.weight", {6, 4});
    add("model.layers.0.mlp.up_proj.weight", {6, 4});
    add("model.layers.0.mlp.down_proj.weight", {4, 6});

    if (include_output) {
        add("lm_head.weight", {4, 4});
    }

    return tensors;
}

static bool write_safetensors(
    const std::string& path,
    const std::vector<FixtureTensor>& tensors
) {
    std::ostringstream header;
    std::vector<uint8_t> payload;

    header << "{";

    for (size_t i = 0; i < tensors.size(); ++i) {
        const FixtureTensor& tensor = tensors[i];
        std::vector<uint8_t> bytes =
            encode_values(tensor.values, tensor.dtype);

        if (i) header << ",";

        const uint64_t begin = payload.size();
        const uint64_t end = begin + bytes.size();

        header << "\"" << tensor.name << "\":{"
               << "\"dtype\":\"" << tensor.dtype << "\","
               << "\"shape\":" << shape_json(tensor.shape) << ","
               << "\"data_offsets\":[" << begin << "," << end << "]"
               << "}";

        payload.insert(payload.end(), bytes.begin(), bytes.end());
    }

    header << "}";

    const std::string json = header.str();

    std::ofstream file(path, std::ios::binary);
    if (!file) return false;

    const uint64_t length = json.size();

    for (unsigned i = 0; i < 8; ++i) {
        file.put(static_cast<char>((length >> (i * 8)) & 0xFF));
    }

    file.write(json.data(), static_cast<std::streamsize>(json.size()));

    if (!payload.empty()) {
        file.write(
            reinterpret_cast<const char*>(payload.data()),
            static_cast<std::streamsize>(payload.size())
        );
    }

    return static_cast<bool>(file);
}

static bool write_config(const std::string& path) {
    const std::string json =
        "{"
        "\"model_type\":\"llama\","
        "\"vocab_size\":4,"
        "\"hidden_size\":4,"
        "\"num_hidden_layers\":1,"
        "\"num_attention_heads\":2,"
        "\"num_key_value_heads\":1,"
        "\"intermediate_size\":6,"
        "\"max_position_embeddings\":16,"
        "\"rope_theta\":10000.0,"
        "\"rms_norm_eps\":0.00001"
        "}";

    std::ofstream file(path);
    file << json;
    return static_cast<bool>(file);
}

static const ModelTensor* find_tensor(
    const std::vector<ModelTensor>& tensors,
    const std::string& name
) {
    for (const auto& tensor : tensors) {
        if (tensor.name == name) return &tensor;
    }

    return nullptr;
}

static void test_import_dtype(
    const std::string& dtype,
    bool include_output
) {
    const std::string suffix = dtype +
        (include_output ? "_with_head" : "_tied");

    const std::string config_path = PREFIX + suffix + ".json";
    const std::string input_path = PREFIX + suffix + ".safetensors";
    const std::string output_path = PREFIX + suffix + ".nm";

    bool config_ok = write_config(config_path);
    check(config_ok, dtype + " fixture config created");

    std::vector<FixtureTensor> fixture =
        make_tensors(dtype, include_output);

    bool source_ok = write_safetensors(input_path, fixture);
    check(source_ok, dtype + " Safetensors fixture created");

    if (!config_ok || !source_ok) return;

    std::string error;

    bool imported = LlamaImporter::import_safetensors(
        config_path,
        input_path,
        output_path,
        &error
    );

    check(
        imported,
        dtype + " model import" +
        (error.empty() ? "" : " (" + error + ")")
    );

    if (!imported) {
        std::remove(config_path.c_str());
        std::remove(input_path.c_str());
        std::remove(output_path.c_str());
        return;
    }

    ModelConfig config;
    std::vector<ModelTensor> tensors;

    bool loaded = ModelLoader::load(
        output_path,
        config,
        tensors,
        &error
    );

    check(loaded, dtype + " output model reload");

    if (loaded) {
        check(config.vocab_size == 4, dtype + " vocab size preserved");
        check(config.hidden_size == 4, dtype + " hidden size preserved");
        check(config.num_layers == 1, dtype + " layer count preserved");
        check(config.num_heads == 2, dtype + " attention heads preserved");
        check(config.num_kv_heads == 1, dtype + " GQA KV heads preserved");
        check(config.rope_layout == 0, dtype + " legacy NM V1 uses default RoPE layout");

        const ModelTensor* embedding =
            find_tensor(tensors, "tok_embeddings.weight");

        check(
            embedding &&
            embedding->value.shape() == std::vector<size_t>({4, 4}),
            dtype + " embedding mapping and shape"
        );

        const ModelTensor* key =
            find_tensor(tensors, "layers.0.attention.wk.weight");

        check(
            key &&
            key->value.shape() == std::vector<size_t>({2, 4}),
            dtype + " GQA key projection shape"
        );

        const ModelTensor* gate =
            find_tensor(tensors, "layers.0.feed_forward.w1.weight");

        check(
            gate &&
            gate->value.shape() == std::vector<size_t>({4, 6}),
            dtype + " gate projection transposed shape"
        );

        if (gate) {
            const float expected = dtype == "F32" ? 10.0f :
                (dtype == "F16" ? 10.0f : 10.0f);

            check(
                std::fabs(gate->value.at2d(1, 2) - expected) < 0.01f,
                dtype + " gate projection transpose values"
            );
        }

        const ModelTensor* up =
            find_tensor(tensors, "layers.0.feed_forward.w3.weight");

        check(
            up &&
            up->value.shape() == std::vector<size_t>({4, 6}),
            dtype + " up projection transposed"
        );

        const ModelTensor* down =
            find_tensor(tensors, "layers.0.feed_forward.w2.weight");

        check(
            down &&
            down->value.shape() == std::vector<size_t>({6, 4}),
            dtype + " down projection transposed"
        );

        const ModelTensor* output =
            find_tensor(tensors, "output.weight");

        check(
            include_output ? output != nullptr : output == nullptr,
            dtype + " optional output head behavior"
        );
    }

    std::remove(config_path.c_str());
    std::remove(input_path.c_str());
    std::remove(output_path.c_str());
}

static void test_missing_tensor() {
    const std::string config_path = PREFIX + "missing.json";
    const std::string input_path = PREFIX + "missing.safetensors";
    const std::string output_path = PREFIX + "missing.nm";

    write_config(config_path);

    auto tensors = make_tensors("F32");
    tensors.erase(
        std::remove_if(
            tensors.begin(),
            tensors.end(),
            [](const FixtureTensor& item) {
                return item.name == "model.norm.weight";
            }
        ),
        tensors.end()
    );

    write_safetensors(input_path, tensors);

    std::string error;

    check(
        !LlamaImporter::import_safetensors(
            config_path, input_path, output_path, &error
        ),
        "Missing required tensor rejected"
    );

    check(
        error.find("model.norm.weight") != std::string::npos,
        "Missing tensor error identifies source tensor"
    );

    std::remove(config_path.c_str());
    std::remove(input_path.c_str());
    std::remove(output_path.c_str());
}

static void test_bad_shape() {
    const std::string config_path = PREFIX + "shape.json";
    const std::string input_path = PREFIX + "shape.safetensors";
    const std::string output_path = PREFIX + "shape.nm";

    write_config(config_path);

    auto tensors = make_tensors("F32");

    for (auto& tensor : tensors) {
        if (tensor.name == "model.layers.0.self_attn.q_proj.weight") {
            tensor.shape = {4, 3};
            tensor.values.resize(12, 1.0f);
        }
    }

    write_safetensors(input_path, tensors);

    std::string error;

    check(
        !LlamaImporter::import_safetensors(
            config_path, input_path, output_path, &error
        ),
        "Incorrect source tensor shape rejected"
    );

    std::remove(config_path.c_str());
    std::remove(input_path.c_str());
    std::remove(output_path.c_str());
}

static void test_non_finite() {
    const std::string config_path = PREFIX + "nan.json";
    const std::string input_path = PREFIX + "nan.safetensors";
    const std::string output_path = PREFIX + "nan.nm";

    write_config(config_path);

    auto tensors = make_tensors("F32");

    for (auto& tensor : tensors) {
        if (tensor.name == "model.norm.weight") {
            tensor.values[0] = std::numeric_limits<float>::quiet_NaN();
        }
    }

    write_safetensors(input_path, tensors);

    std::string error;

    check(
        !LlamaImporter::import_safetensors(
            config_path, input_path, output_path, &error
        ),
        "Non-finite tensor values rejected"
    );

    std::remove(config_path.c_str());
    std::remove(input_path.c_str());
    std::remove(output_path.c_str());
}

static void test_invalid_config() {
    const std::string config_path = PREFIX + "invalid.json";
    const std::string input_path = PREFIX + "invalid.safetensors";
    const std::string output_path = PREFIX + "invalid.nm";

    {
        std::ofstream file(config_path);
        file << "{\"vocab_size\":4,\"hidden_size\":4}";
    }

    std::string error;

    check(
        !LlamaImporter::import_safetensors(
            config_path, input_path, output_path, &error
        ),
        "Incomplete model config rejected"
    );

    std::remove(config_path.c_str());
    std::remove(input_path.c_str());
    std::remove(output_path.c_str());
}

int main() {
    std::cout << "========== LLAMA IMPORTER TESTS ==========\n";

    test_import_dtype("F32", true);
    test_import_dtype("F16", true);
    test_import_dtype("BF16", true);
    test_import_dtype("F32", false);

    test_missing_tensor();
    test_bad_shape();
    test_non_finite();
    test_invalid_config();

    std::cout << "\n========== RESULTS ==========\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

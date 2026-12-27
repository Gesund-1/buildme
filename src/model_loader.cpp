#include "model_loader.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace nm {
namespace {

constexpr char MAGIC[8] = {
    'G', 'E', 'M', 'I', 'N', 'D', '1', '\0'
};

constexpr char LEGACY_MAGIC[8] = {
    'N', 'A', 'N', 'O', 'M', 'D', '1', '\0'
};

constexpr uint32_t FORMAT_VERSION = 1;
constexpr uint32_t ENDIAN_MARKER = 0x01020304;
constexpr uint8_t DTYPE_FLOAT32 = 1;
constexpr uint8_t DTYPE_INT8 = 2;
constexpr uint8_t DTYPE_INT4 = 3;
constexpr char QUANT_MAGIC[8] = {'G', 'E', 'M', 'I', 'N', 'Q', '1', '\0'};
constexpr char LEGACY_QUANT_MAGIC[8] = {'N', 'A', 'N', 'O', 'M', 'Q', '1', '\0'};
constexpr uint32_t QUANT_FORMAT_VERSION = 1;

constexpr uint64_t MAX_FILE_SIZE = 512ULL * 1024ULL * 1024ULL;
constexpr uint32_t MAX_TENSORS = 100000;
constexpr uint16_t MAX_NAME_LENGTH = 255;
constexpr uint8_t MAX_RANK = 8;
constexpr uint64_t MAX_TENSOR_ELEMENTS = 100000000ULL;

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

bool write_u8(std::ostream& out, uint8_t value) {
    out.put(static_cast<char>(value));
    return out.good();
}

bool write_u16(std::ostream& out, uint16_t value) {
    return write_u8(out, value & 0xFF) &&
           write_u8(out, (value >> 8) & 0xFF);
}

bool write_u32(std::ostream& out, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        if (!write_u8(out, (value >> (i * 8)) & 0xFF)) {
            return false;
        }
    }
    return true;
}

bool write_u64(std::ostream& out, uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        if (!write_u8(out, (value >> (i * 8)) & 0xFF)) {
            return false;
        }
    }
    return true;
}

bool read_u8(std::istream& in, uint8_t& value) {
    int c = in.get();

    if (c == EOF) {
        return false;
    }

    value = static_cast<uint8_t>(c);
    return true;
}

bool read_u16(std::istream& in, uint16_t& value) {
    uint8_t a, b;

    if (!read_u8(in, a) || !read_u8(in, b)) {
        return false;
    }

    value = static_cast<uint16_t>(a) |
            (static_cast<uint16_t>(b) << 8);

    return true;
}

bool read_u32(std::istream& in, uint32_t& value) {
    value = 0;

    for (int i = 0; i < 4; ++i) {
        uint8_t byte;

        if (!read_u8(in, byte)) {
            return false;
        }

        value |= static_cast<uint32_t>(byte) << (i * 8);
    }

    return true;
}

bool read_u64(std::istream& in, uint64_t& value) {
    value = 0;

    for (int i = 0; i < 8; ++i) {
        uint8_t byte;

        if (!read_u8(in, byte)) {
            return false;
        }

        value |= static_cast<uint64_t>(byte) << (i * 8);
    }

    return true;
}

bool write_float(std::ostream& out, float value) {
    static_assert(sizeof(float) == 4,
                  "NanoMind requires 32-bit float");

    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));

    return write_u32(out, bits);
}

bool read_float(std::istream& in, float& value) {
    uint32_t bits;

    if (!read_u32(in, bits)) {
        return false;
    }

    std::memcpy(&value, &bits, sizeof(value));
    return true;
}

bool valid_tensor_name(const std::string& name) {
    if (name.empty() || name.size() > MAX_NAME_LENGTH) {
        return false;
    }

    for (unsigned char c : name) {
        if (c < 32 || c > 126) {
            return false;
        }
    }

    return true;
}

bool calculate_elements(
    const std::vector<size_t>& shape,
    uint64_t& elements
) {
    if (shape.empty() || shape.size() > MAX_RANK) {
        return false;
    }

    elements = 1;

    for (size_t dimension : shape) {
        if (dimension == 0) {
            return false;
        }

        if (elements > MAX_TENSOR_ELEMENTS / dimension) {
            return false;
        }

        elements *= dimension;
    }

    return true;
}

bool check_file_size(
    std::istream& in,
    uint64_t& file_size
) {
    in.seekg(0, std::ios::end);

    std::streampos end = in.tellg();

    if (end < 0) {
        return false;
    }

    file_size = static_cast<uint64_t>(end);

    if (file_size > MAX_FILE_SIZE) {
        return false;
    }

    in.seekg(0, std::ios::beg);
    return in.good();
}

} // namespace

ModelTensor::ModelTensor(
    const std::string& tensor_name,
    const Tensor& tensor_value
)
    : name(tensor_name),
      value(tensor_value) {
}

ModelQuantizedTensor::ModelQuantizedTensor(
    const std::string& tensor_name,
    const QuantizedTensor& tensor_value
)
    : name(tensor_name), value(tensor_value) {
}

// ==================================================
// CONFIG VALIDATION
// ==================================================

bool ModelLoader::validate_config(
    const ModelConfig& config,
    std::string* error
) {
    if (config.vocab_size == 0 ||
        config.hidden_size == 0 ||
        config.num_layers == 0 ||
        config.num_heads == 0 ||
        config.num_kv_heads == 0 ||
        config.intermediate_size == 0 ||
        config.context_length == 0) {

        set_error(error, "Model configuration contains zero values");
        return false;
    }

    if (config.num_heads > config.hidden_size) {
        set_error(error, "Number of heads exceeds hidden size");
        return false;
    }

    if (config.hidden_size % config.num_heads != 0) {
        set_error(error, "Hidden size must be divisible by num_heads");
        return false;
    }

    if (config.num_kv_heads > config.num_heads ||
        config.num_heads % config.num_kv_heads != 0) {
        set_error(error, "Invalid grouped-query attention configuration");
        return false;
    }

    if (config.num_layers > 1000 ||
        config.vocab_size > 10000000 ||
        config.hidden_size > 1000000 ||
        config.intermediate_size > 4000000 ||
        config.context_length > 10000000) {

        set_error(error, "Model configuration exceeds safety limits");
        return false;
    }

    if (!std::isfinite(config.rope_theta) ||
        config.rope_theta <= 0.0) {
        set_error(error, "Invalid RoPE theta");
        return false;
    }

    if (!std::isfinite(config.rms_norm_epsilon) ||
        config.rms_norm_epsilon <= 0.0f) {
        set_error(error, "Invalid RMSNorm epsilon");
        return false;
    }

    if (config.rope_layout > 1) {
        set_error(error, "Unsupported RoPE layout");
        return false;
    }

    return true;
}

// ==================================================
// SAVE MODEL
// ==================================================

bool ModelLoader::save(
    const std::string& path,
    const ModelConfig& config,
    const std::vector<ModelTensor>& tensors,
    std::string* error
) {
    try {
        if (!validate_config(config, error)) {
            return false;
        }

        if (tensors.empty() || tensors.size() > MAX_TENSORS) {
            set_error(error, "Invalid tensor count");
            return false;
        }

        std::set<std::string> names;
        uint64_t estimated_size = 44;

        for (const auto& item : tensors) {
            if (!valid_tensor_name(item.name)) {
                set_error(error, "Invalid tensor name");
                return false;
            }

            if (!names.insert(item.name).second) {
                set_error(error, "Duplicate tensor name: " + item.name);
                return false;
            }

            uint64_t elements = 0;

            if (!calculate_elements(item.value.shape(), elements) ||
                elements != item.value.numel()) {
                set_error(error, "Invalid tensor shape: " + item.name);
                return false;
            }

            uint64_t bytes = elements * sizeof(float);

            estimated_size += 4 + item.name.size();
            estimated_size += item.value.shape().size() * 8;
            estimated_size += bytes;

            if (estimated_size > MAX_FILE_SIZE) {
                set_error(error, "Model exceeds maximum file size");
                return false;
            }
        }

        std::ofstream out(path, std::ios::binary | std::ios::trunc);

        if (!out.is_open()) {
            set_error(error, "Cannot open model file for writing");
            return false;
        }

        out.write(MAGIC, sizeof(MAGIC));

        bool ok =
            write_u32(out, FORMAT_VERSION) &&
            write_u32(out, ENDIAN_MARKER) &&
            write_u32(out, config.vocab_size) &&
            write_u32(out, config.hidden_size) &&
            write_u32(out, config.num_layers) &&
            write_u32(out, config.num_heads) &&
            write_u32(out, config.num_kv_heads) &&
            write_u32(out, config.intermediate_size) &&
            write_u32(out, config.context_length) &&
            write_u32(out, static_cast<uint32_t>(tensors.size()));

        if (!ok) {
            set_error(error, "Failed writing model header");
            return false;
        }

        for (const auto& item : tensors) {
            uint16_t name_length =
                static_cast<uint16_t>(item.name.size());

            uint8_t rank =
                static_cast<uint8_t>(item.value.shape().size());

            ok =
                write_u16(out, name_length) &&
                write_u8(out, rank) &&
                write_u8(out, DTYPE_FLOAT32);

            if (!ok) {
                set_error(error, "Failed writing tensor metadata");
                return false;
            }

            out.write(
                item.name.data(),
                static_cast<std::streamsize>(item.name.size())
            );

            for (size_t dimension : item.value.shape()) {
                if (!write_u64(out, dimension)) {
                    set_error(error, "Failed writing tensor dimensions");
                    return false;
                }
            }

            for (float value : item.value.data()) {
                if (!write_float(out, value)) {
                    set_error(error, "Failed writing tensor data");
                    return false;
                }
            }
        }

        out.flush();

        if (!out.good()) {
            set_error(error, "Model file write failed");
            return false;
        }

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// LOAD MODEL
// ==================================================

bool ModelLoader::load(
    const std::string& path,
    ModelConfig& config,
    std::vector<ModelTensor>& tensors,
    std::string* error
) {
    try {
        std::ifstream in(path, std::ios::binary);

        if (!in.is_open()) {
            set_error(error, "Cannot open model file");
            return false;
        }

        uint64_t file_size = 0;

        if (!check_file_size(in, file_size) || file_size < 44) {
            set_error(error, "Invalid or oversized model file");
            return false;
        }

        char magic[sizeof(MAGIC)];

        in.read(magic, sizeof(magic));

        if (!in.good() ||
            (std::memcmp(magic, MAGIC, sizeof(MAGIC)) != 0 &&
             std::memcmp(magic, LEGACY_MAGIC, sizeof(LEGACY_MAGIC)) != 0)) {
            set_error(error, "Invalid GeMind model magic");
            return false;
        }

        uint32_t version;
        uint32_t endian;
        uint32_t tensor_count;

        ModelConfig new_config;

        bool ok =
            read_u32(in, version) &&
            read_u32(in, endian) &&
            read_u32(in, new_config.vocab_size) &&
            read_u32(in, new_config.hidden_size) &&
            read_u32(in, new_config.num_layers) &&
            read_u32(in, new_config.num_heads) &&
            read_u32(in, new_config.num_kv_heads) &&
            read_u32(in, new_config.intermediate_size) &&
            read_u32(in, new_config.context_length) &&
            read_u32(in, tensor_count);

        if (!ok) {
            set_error(error, "Truncated model header");
            return false;
        }

        if (version != FORMAT_VERSION) {
            set_error(error, "Unsupported model format version");
            return false;
        }

        if (endian != ENDIAN_MARKER) {
            set_error(error, "Invalid endian marker");
            return false;
        }

        if (!validate_config(new_config, error)) {
            return false;
        }

        if (tensor_count == 0 || tensor_count > MAX_TENSORS) {
            set_error(error, "Invalid tensor count");
            return false;
        }

        std::vector<ModelTensor> loaded_tensors;
        loaded_tensors.reserve(tensor_count);

        std::set<std::string> names;

        for (uint32_t i = 0; i < tensor_count; ++i) {
            uint16_t name_length;
            uint8_t rank;
            uint8_t dtype;

            if (!read_u16(in, name_length) ||
                !read_u8(in, rank) ||
                !read_u8(in, dtype)) {
                set_error(error, "Truncated tensor metadata");
                return false;
            }

            if (name_length == 0 ||
                name_length > MAX_NAME_LENGTH ||
                rank == 0 ||
                rank > MAX_RANK ||
                dtype != DTYPE_FLOAT32) {

                set_error(error, "Invalid tensor metadata");
                return false;
            }

            std::string name(name_length, '\0');

            in.read(
                &name[0],
                static_cast<std::streamsize>(name_length)
            );

            if (!in.good() || !valid_tensor_name(name)) {
                set_error(error, "Invalid tensor name in model");
                return false;
            }

            if (!names.insert(name).second) {
                set_error(error, "Duplicate tensor name in model");
                return false;
            }

            std::vector<size_t> shape;
            shape.reserve(rank);

            uint64_t elements = 0;

            for (uint8_t d = 0; d < rank; ++d) {
                uint64_t dimension;

                if (!read_u64(in, dimension) ||
                    dimension == 0 ||
                    dimension > std::numeric_limits<size_t>::max()) {

                    set_error(error, "Invalid tensor dimension");
                    return false;
                }

                shape.push_back(static_cast<size_t>(dimension));
            }

            if (!calculate_elements(shape, elements)) {
                set_error(error, "Tensor element count exceeds limit");
                return false;
            }

            uint64_t data_bytes = elements * sizeof(float);

            std::streampos current = in.tellg();

            if (current < 0 ||
                static_cast<uint64_t>(current) > file_size ||
                data_bytes > file_size - static_cast<uint64_t>(current)) {

                set_error(error, "Tensor data exceeds file boundary");
                return false;
            }

            std::vector<float> data(
                static_cast<size_t>(elements)
            );

            for (uint64_t j = 0; j < elements; ++j) {
                if (!read_float(in, data[static_cast<size_t>(j)])) {
                    set_error(error, "Truncated tensor data");
                    return false;
                }
            }

            Tensor tensor(shape, std::move(data));

            loaded_tensors.emplace_back(name, tensor);
        }

        if (in.peek() != EOF) {
            set_error(error, "Unexpected trailing data in model");
            return false;
        }

        // Only update caller data after complete successful loading.
        config = new_config;
        tensors = std::move(loaded_tensors);

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}


// ==================================================
// CONVERT FP32 WEIGHTS TO MIXED QUANTIZED STORAGE
// ==================================================

bool ModelLoader::quantize_tensors(
    const std::vector<ModelTensor>& source,
    uint8_t bits,
    std::vector<ModelTensor>& float_tensors,
    std::vector<ModelQuantizedTensor>& quantized_tensors,
    std::string* error
) {
    if (bits != 8 && bits != 4) {
        set_error(error, "Quantization bits must be 8 or 4");
        return false;
    }
    try {
        std::vector<ModelTensor> new_float;
        std::vector<ModelQuantizedTensor> new_quantized;
        std::set<std::string> names;
        for (const auto& item : source) {
            if (!valid_tensor_name(item.name) || !names.insert(item.name).second) {
                set_error(error, "Invalid or duplicate tensor: " + item.name);
                return false;
            }
            // All matrices, including token embeddings, are stored quantized.
            // One-dimensional normalization weights remain FP32.
            const bool quantize = item.value.ndim() == 2;
            if (!quantize) {
                new_float.emplace_back(item.name, item.value);
                continue;
            }
            Tensor prepared = item.value;
            if (item.name.find("feed_forward.w1.weight") != std::string::npos ||
                item.name.find("feed_forward.w2.weight") != std::string::npos ||
                item.name.find("feed_forward.w3.weight") != std::string::npos) {
                prepared = transpose(prepared);
            }
            QuantizedTensor q;
            const bool ok = bits == 8
                ? Quantization::quantize_int8(prepared, q, error)
                : Quantization::quantize_int4(prepared, q, error);
            if (!ok) {
                if (error && !error->empty()) *error = item.name + ": " + *error;
                return false;
            }
            new_quantized.emplace_back(item.name, q);
        }
        float_tensors = std::move(new_float);
        quantized_tensors = std::move(new_quantized);
        if (error) error->clear();
        return true;
    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// MIXED FP32 / INT8 / INT4 MODEL FORMAT
// ==================================================

bool ModelLoader::save_quantized(
    const std::string& path,
    const ModelConfig& config,
    const std::vector<ModelTensor>& float_tensors,
    const std::vector<ModelQuantizedTensor>& quantized_tensors,
    std::string* error
) {
    try {
        if (!validate_config(config, error)) return false;
        const size_t total = float_tensors.size() + quantized_tensors.size();
        if (total == 0 || total > MAX_TENSORS) {
            set_error(error, "Invalid mixed model tensor count");
            return false;
        }

        std::set<std::string> names;
        uint64_t estimated = 44;
        for (const auto& item : float_tensors) {
            uint64_t elements = 0;
            if (!valid_tensor_name(item.name) || !names.insert(item.name).second ||
                !calculate_elements(item.value.shape(), elements) ||
                elements != item.value.numel()) {
                set_error(error, "Invalid or duplicate FP32 tensor: " + item.name);
                return false;
            }
            for (float v : item.value.data()) {
                if (!std::isfinite(v)) {
                    set_error(error, "Non-finite FP32 tensor: " + item.name);
                    return false;
                }
            }
            estimated += 4 + item.name.size() + item.value.shape().size() * 8 + elements * 4;
            if (estimated > MAX_FILE_SIZE) {
                set_error(error, "Mixed model exceeds maximum file size");
                return false;
            }
        }
        for (const auto& item : quantized_tensors) {
            if (!valid_tensor_name(item.name) || !names.insert(item.name).second ||
                !Quantization::validate(item.value, error)) {
                if (error && !error->empty()) *error = item.name + ": " + *error;
                else set_error(error, "Invalid or duplicate quantized tensor: " + item.name);
                return false;
            }
            estimated += 4 + item.name.size() + item.value.shape.size() * 8 + 12 +
                         item.value.data.size();
            if (estimated > MAX_FILE_SIZE) {
                set_error(error, "Mixed model exceeds maximum file size");
                return false;
            }
        }

        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            set_error(error, "Cannot open quantized model for writing");
            return false;
        }
        out.write(QUANT_MAGIC, sizeof(QUANT_MAGIC));
        bool ok = write_u32(out, QUANT_FORMAT_VERSION) &&
            write_u32(out, ENDIAN_MARKER) &&
            write_u32(out, config.vocab_size) &&
            write_u32(out, config.hidden_size) &&
            write_u32(out, config.num_layers) &&
            write_u32(out, config.num_heads) &&
            write_u32(out, config.num_kv_heads) &&
            write_u32(out, config.intermediate_size) &&
            write_u32(out, config.context_length) &&
            write_u32(out, static_cast<uint32_t>(total));
        if (!ok) {
            set_error(error, "Failed writing quantized model header");
            return false;
        }

        auto write_name_and_shape = [&](const std::string& name,
                                        const std::vector<size_t>& shape,
                                        uint8_t dtype) {
            if (!write_u16(out, static_cast<uint16_t>(name.size())) ||
                !write_u8(out, static_cast<uint8_t>(shape.size())) ||
                !write_u8(out, dtype)) return false;
            out.write(name.data(), static_cast<std::streamsize>(name.size()));
            for (size_t d : shape) if (!write_u64(out, d)) return false;
            return out.good();
        };

        for (const auto& item : float_tensors) {
            if (!write_name_and_shape(item.name, item.value.shape(), DTYPE_FLOAT32)) {
                set_error(error, "Failed writing FP32 tensor metadata");
                return false;
            }
            for (float v : item.value.data()) {
                if (!write_float(out, v)) {
                    set_error(error, "Failed writing FP32 tensor data");
                    return false;
                }
            }
        }

        for (const auto& item : quantized_tensors) {
            const uint8_t dtype = item.value.bits == 8 ? DTYPE_INT8 : DTYPE_INT4;
            if (!write_name_and_shape(item.name, item.value.shape, dtype) ||
                !write_float(out, item.value.scale) ||
                !write_u64(out, item.value.original_elements)) {
                set_error(error, "Failed writing quantized tensor metadata");
                return false;
            }
            out.write(reinterpret_cast<const char*>(item.value.data.data()),
                      static_cast<std::streamsize>(item.value.data.size()));
            if (!out.good()) {
                set_error(error, "Failed writing quantized tensor data");
                return false;
            }
        }
        out.flush();
        if (!out.good()) {
            set_error(error, "Quantized model write failed");
            return false;
        }
        if (error) error->clear();
        return true;
    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

bool ModelLoader::load_quantized(
    const std::string& path,
    ModelConfig& config,
    std::vector<ModelTensor>& float_tensors,
    std::vector<ModelQuantizedTensor>& quantized_tensors,
    std::string* error
) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) {
            set_error(error, "Cannot open quantized model file");
            return false;
        }
        uint64_t file_size = 0;
        if (!check_file_size(in, file_size) || file_size < 44) {
            set_error(error, "Invalid or oversized quantized model file");
            return false;
        }
        char magic[8];
        in.read(magic, sizeof(magic));
        if (!in.good() ||
            (std::memcmp(magic, QUANT_MAGIC, sizeof(magic)) != 0 &&
             std::memcmp(magic, LEGACY_QUANT_MAGIC, sizeof(magic)) != 0)) {
            set_error(error, "Invalid GeMind quantized model magic");
            return false;
        }
        uint32_t version = 0, endian = 0, count = 0;
        ModelConfig new_config;
        bool ok = read_u32(in, version) && read_u32(in, endian) &&
            read_u32(in, new_config.vocab_size) &&
            read_u32(in, new_config.hidden_size) &&
            read_u32(in, new_config.num_layers) &&
            read_u32(in, new_config.num_heads) &&
            read_u32(in, new_config.num_kv_heads) &&
            read_u32(in, new_config.intermediate_size) &&
            read_u32(in, new_config.context_length) && read_u32(in, count);
        if (!ok || version != QUANT_FORMAT_VERSION || endian != ENDIAN_MARKER) {
            set_error(error, "Invalid quantized model header or version");
            return false;
        }
        if (!validate_config(new_config, error)) return false;
        if (count == 0 || count > MAX_TENSORS) {
            set_error(error, "Invalid quantized model tensor count");
            return false;
        }

        std::vector<ModelTensor> new_float;
        std::vector<ModelQuantizedTensor> new_quantized;
        std::set<std::string> names;
        new_float.reserve(count);
        new_quantized.reserve(count);

        for (uint32_t i = 0; i < count; ++i) {
            uint16_t name_length = 0;
            uint8_t rank = 0, dtype = 0;
            if (!read_u16(in, name_length) || !read_u8(in, rank) || !read_u8(in, dtype) ||
                name_length == 0 || name_length > MAX_NAME_LENGTH ||
                rank == 0 || rank > MAX_RANK ||
                (dtype != DTYPE_FLOAT32 && dtype != DTYPE_INT8 && dtype != DTYPE_INT4)) {
                set_error(error, "Invalid quantized tensor metadata");
                return false;
            }
            std::string name(name_length, '\0');
            in.read(&name[0], static_cast<std::streamsize>(name_length));
            if (!in.good() || !valid_tensor_name(name) || !names.insert(name).second) {
                set_error(error, "Invalid or duplicate tensor name in quantized model");
                return false;
            }
            std::vector<size_t> shape;
            shape.reserve(rank);
            uint64_t elements = 0;
            for (uint8_t d = 0; d < rank; ++d) {
                uint64_t dimension = 0;
                if (!read_u64(in, dimension) || dimension > std::numeric_limits<size_t>::max()) {
                    set_error(error, "Invalid tensor dimensions in quantized model");
                    return false;
                }
                shape.push_back(static_cast<size_t>(dimension));
            }
            if (!calculate_elements(shape, elements)) {
                set_error(error, "Invalid tensor shape in quantized model");
                return false;
            }
            if (dtype == DTYPE_FLOAT32) {
                const std::streampos pos = in.tellg();
                const uint64_t bytes = elements * sizeof(float);
                if (pos < 0 || static_cast<uint64_t>(pos) > file_size ||
                    bytes > file_size - static_cast<uint64_t>(pos)) {
                    set_error(error, "FP32 tensor exceeds quantized model file boundary");
                    return false;
                }
                std::vector<float> values(static_cast<size_t>(elements));
                for (uint64_t j = 0; j < elements; ++j) {
                    if (!read_float(in, values[static_cast<size_t>(j)]) ||
                        !std::isfinite(values[static_cast<size_t>(j)])) {
                        set_error(error, "Invalid or truncated FP32 tensor data");
                        return false;
                    }
                }
                new_float.emplace_back(name, Tensor(shape, std::move(values)));
            } else {
                QuantizedTensor q;
                q.shape = std::move(shape);
                q.bits = dtype == DTYPE_INT8 ? 8 : 4;
                uint64_t expected = 0;
                if (!read_float(in, q.scale) || !read_u64(in, q.original_elements) ||
                    q.original_elements != elements) {
                    set_error(error, "Invalid quantized tensor scale or element count");
                    return false;
                }
                expected = q.bits == 8 ? elements : (elements + 1) / 2;
                const std::streampos pos = in.tellg();
                if (pos < 0 || static_cast<uint64_t>(pos) > file_size ||
                    expected > file_size - static_cast<uint64_t>(pos)) {
                    set_error(error, "Quantized tensor exceeds file boundary");
                    return false;
                }
                q.data.resize(static_cast<size_t>(expected));
                in.read(reinterpret_cast<char*>(q.data.data()),
                        static_cast<std::streamsize>(q.data.size()));
                if (!in.good() || !Quantization::validate(q, error)) {
                    if (error && !error->empty()) *error = name + ": " + *error;
                    else set_error(error, "Invalid quantized tensor data");
                    return false;
                }
                new_quantized.emplace_back(name, q);
            }
        }
        if (in.peek() != EOF) {
            set_error(error, "Unexpected trailing data in quantized model");
            return false;
        }
        config = new_config;
        float_tensors = std::move(new_float);
        quantized_tensors = std::move(new_quantized);
        if (error) error->clear();
        return true;
    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

} // namespace nm

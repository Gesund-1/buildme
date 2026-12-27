#include "quantization.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <utility>

namespace nm {
namespace {

constexpr char MAGIC[8] = {
    'G', 'E', 'M', 'Q', 'U', 'A', 'N', '1'
};

constexpr char LEGACY_MAGIC[8] = {
    'N', 'M', 'Q', 'U', 'A', 'N', 'T', '1'
};

constexpr uint32_t VERSION = 1;
constexpr uint8_t INT8_BITS = 8;
constexpr uint8_t INT4_BITS = 4;
constexpr uint8_t MAX_RANK = 8;
constexpr uint64_t MAX_ELEMENTS = 100000000ULL;
constexpr uint64_t MAX_FILE_SIZE = 512ULL * 1024ULL * 1024ULL;

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

bool calculate_elements(
    const std::vector<size_t>& shape,
    uint64_t& count
) {
    if (shape.empty() || shape.size() > MAX_RANK) {
        return false;
    }

    count = 1;

    for (size_t dimension : shape) {
        if (dimension == 0 ||
            count > MAX_ELEMENTS / dimension) {
            return false;
        }

        count *= dimension;
    }

    return true;
}

bool write_u8(std::ostream& out, uint8_t value) {
    out.put(static_cast<char>(value));
    return out.good();
}

bool write_u32(std::ostream& out, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        if (!write_u8(
                out,
                static_cast<uint8_t>((value >> (i * 8)) & 0xFF)
            )) {
            return false;
        }
    }

    return true;
}

bool write_u64(std::ostream& out, uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        if (!write_u8(
                out,
                static_cast<uint8_t>((value >> (i * 8)) & 0xFF)
            )) {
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

int8_t quantize_value(float value, float scale) {
    int quantized = static_cast<int>(
        std::round(value / scale)
    );

    quantized = std::max(-127, std::min(127, quantized));

    return static_cast<int8_t>(quantized);
}

int8_t quantize_int4_value(float value, float scale) {
    int quantized = static_cast<int>(
        std::round(value / scale)
    );

    quantized = std::max(-7, std::min(7, quantized));

    return static_cast<int8_t>(quantized);
}

uint8_t encode_nibble(int8_t value) {
    return static_cast<uint8_t>(value) & 0x0F;
}

int8_t decode_nibble(uint8_t value) {
    value &= 0x0F;

    if (value & 0x08) {
        return static_cast<int8_t>(value - 16);
    }

    return static_cast<int8_t>(value);
}

} // namespace

// ==================================================
// VALIDATION
// ==================================================

bool Quantization::validate(
    const QuantizedTensor& tensor,
    std::string* error
) {
    if (tensor.bits != INT8_BITS &&
        tensor.bits != INT4_BITS) {
        set_error(error, "Unsupported quantization bit width");
        return false;
    }

    if (!std::isfinite(tensor.scale) ||
        tensor.scale <= 0.0f) {
        set_error(error, "Invalid quantization scale");
        return false;
    }

    uint64_t elements = 0;

    if (!calculate_elements(tensor.shape, elements)) {
        set_error(error, "Invalid tensor shape");
        return false;
    }

    if (elements != tensor.original_elements) {
        set_error(error, "Tensor element count mismatch");
        return false;
    }

    uint64_t expected_bytes =
        tensor.bits == INT8_BITS
            ? elements
            : (elements + 1) / 2;

    if (tensor.data.size() != expected_bytes) {
        set_error(error, "Quantized data size mismatch");
        return false;
    }

    if (tensor.bits == INT4_BITS &&
        (elements % 2 != 0)) {
        uint8_t unused = tensor.data.back() >> 4;

        if (unused != 0) {
            set_error(error, "Invalid unused INT4 nibble");
            return false;
        }
    }

    return true;
}

// ==================================================
// QUANTIZE INT8
// ==================================================

bool Quantization::quantize_int8(
    const Tensor& input,
    QuantizedTensor& output,
    std::string* error
) {
    try {
        const auto& values = input.data();

        uint64_t elements = 0;

        if (!calculate_elements(input.shape(), elements) ||
            elements != input.numel() ||
            values.size() != elements) {
            set_error(error, "Invalid input tensor");
            return false;
        }

        float maximum = 0.0f;

        for (float value : values) {
            if (!std::isfinite(value)) {
                set_error(error, "Input contains NaN or infinity");
                return false;
            }

            maximum = std::max(maximum, std::fabs(value));
        }

        QuantizedTensor result;
        result.shape = input.shape();
        result.bits = INT8_BITS;
        result.original_elements = elements;
        result.scale = maximum == 0.0f ? 1.0f : maximum / 127.0f;
        result.data.resize(static_cast<size_t>(elements));

        for (size_t i = 0; i < values.size(); ++i) {
            int8_t q = quantize_value(values[i], result.scale);

            result.data[i] = static_cast<uint8_t>(q);
        }

        output = std::move(result);
        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// QUANTIZE INT4
// ==================================================

bool Quantization::quantize_int4(
    const Tensor& input,
    QuantizedTensor& output,
    std::string* error
) {
    try {
        const auto& values = input.data();

        uint64_t elements = 0;

        if (!calculate_elements(input.shape(), elements) ||
            elements != input.numel() ||
            values.size() != elements) {
            set_error(error, "Invalid input tensor");
            return false;
        }

        float maximum = 0.0f;

        for (float value : values) {
            if (!std::isfinite(value)) {
                set_error(error, "Input contains NaN or infinity");
                return false;
            }

            maximum = std::max(maximum, std::fabs(value));
        }

        QuantizedTensor result;
        result.shape = input.shape();
        result.bits = INT4_BITS;
        result.original_elements = elements;
        result.scale = maximum == 0.0f ? 1.0f : maximum / 7.0f;

        result.data.assign(
            static_cast<size_t>((elements + 1) / 2),
            0
        );

        for (size_t i = 0; i < values.size(); ++i) {
            int8_t q = quantize_int4_value(
                values[i],
                result.scale
            );

            uint8_t nibble = encode_nibble(q);
            size_t byte_index = i / 2;

            if (i % 2 == 0) {
                result.data[byte_index] |= nibble;
            } else {
                result.data[byte_index] |=
                    static_cast<uint8_t>(nibble << 4);
            }
        }

        output = std::move(result);
        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// DEQUANTIZE
// ==================================================

bool Quantization::dequantize(
    const QuantizedTensor& input,
    Tensor& output,
    std::string* error
) {
    try {
        if (!validate(input, error)) {
            return false;
        }

        std::vector<float> values(
            static_cast<size_t>(input.original_elements)
        );

        if (input.bits == INT8_BITS) {
            for (size_t i = 0; i < values.size(); ++i) {
                int8_t q = static_cast<int8_t>(input.data[i]);
                values[i] = static_cast<float>(q) * input.scale;
            }
        } else {
            for (size_t i = 0; i < values.size(); ++i) {
                uint8_t packed = input.data[i / 2];

                uint8_t nibble =
                    (i % 2 == 0)
                        ? packed & 0x0F
                        : (packed >> 4) & 0x0F;

                int8_t q = decode_nibble(nibble);

                values[i] = static_cast<float>(q) * input.scale;
            }
        }

        Tensor result(input.shape, std::move(values));
        output = std::move(result);

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// SAVE QUANTIZED TENSOR
// ==================================================

bool Quantization::save(
    const std::string& path,
    const QuantizedTensor& tensor,
    std::string* error
) {
    try {
        if (!validate(tensor, error)) {
            return false;
        }

        std::ofstream out(
            path,
            std::ios::binary | std::ios::trunc
        );

        if (!out.is_open()) {
            set_error(error, "Cannot open quantized file");
            return false;
        }

        out.write(MAGIC, sizeof(MAGIC));

        bool ok =
            write_u32(out, VERSION) &&
            write_u8(out, tensor.bits) &&
            write_u8(out, static_cast<uint8_t>(tensor.shape.size())) &&
            write_u32(out, 0) &&
            write_u64(out, tensor.original_elements);

        uint32_t scale_bits = 0;
        std::memcpy(&scale_bits, &tensor.scale, sizeof(scale_bits));

        ok = ok && write_u32(out, scale_bits);

        for (size_t dimension : tensor.shape) {
            ok = ok && write_u64(out, dimension);
        }

        if (!ok) {
            set_error(error, "Failed writing quantized metadata");
            return false;
        }

        out.write(
            reinterpret_cast<const char*>(tensor.data.data()),
            static_cast<std::streamsize>(tensor.data.size())
        );

        out.flush();

        if (!out.good()) {
            set_error(error, "Failed writing quantized data");
            return false;
        }

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

// ==================================================
// LOAD QUANTIZED TENSOR
// ==================================================

bool Quantization::load(
    const std::string& path,
    QuantizedTensor& tensor,
    std::string* error
) {
    try {
        std::ifstream in(path, std::ios::binary);

        if (!in.is_open()) {
            set_error(error, "Cannot open quantized file");
            return false;
        }

        in.seekg(0, std::ios::end);

        std::streampos end = in.tellg();

        if (end < 0 ||
            static_cast<uint64_t>(end) > MAX_FILE_SIZE) {
            set_error(error, "Invalid quantized file size");
            return false;
        }

        uint64_t file_size = static_cast<uint64_t>(end);
        in.seekg(0, std::ios::beg);

        if (file_size < 30) {
            set_error(error, "Quantized file is too small");
            return false;
        }

        char magic[sizeof(MAGIC)];
        in.read(magic, sizeof(magic));

        if (!in.good() ||
            (std::memcmp(magic, MAGIC, sizeof(MAGIC)) != 0 &&
             std::memcmp(magic, LEGACY_MAGIC, sizeof(LEGACY_MAGIC)) != 0)) {
            set_error(error, "Invalid quantized file magic");
            return false;
        }

        uint32_t version;
        uint8_t bits;
        uint8_t rank;
        uint32_t reserved;
        uint64_t elements;
        uint32_t scale_bits;

        if (!read_u32(in, version) ||
            !read_u8(in, bits) ||
            !read_u8(in, rank) ||
            !read_u32(in, reserved) ||
            !read_u64(in, elements) ||
            !read_u32(in, scale_bits)) {
            set_error(error, "Truncated quantized header");
            return false;
        }

        if (version != VERSION ||
            reserved != 0 ||
            rank == 0 ||
            rank > MAX_RANK ||
            (bits != INT8_BITS && bits != INT4_BITS)) {
            set_error(error, "Unsupported quantized format");
            return false;
        }

        QuantizedTensor result;
        result.bits = bits;
        result.original_elements = elements;

        std::memcpy(
            &result.scale,
            &scale_bits,
            sizeof(result.scale)
        );

        result.shape.reserve(rank);

        for (uint8_t i = 0; i < rank; ++i) {
            uint64_t dimension;

            if (!read_u64(in, dimension) ||
                dimension == 0 ||
                dimension > std::numeric_limits<size_t>::max()) {
                set_error(error, "Invalid quantized shape");
                return false;
            }

            result.shape.push_back(
                static_cast<size_t>(dimension)
            );
        }

        uint64_t calculated = 0;

        if (!calculate_elements(result.shape, calculated) ||
            calculated != elements) {
            set_error(error, "Quantized element count mismatch");
            return false;
        }

        uint64_t expected_bytes =
            bits == INT8_BITS
                ? elements
                : (elements + 1) / 2;

        std::streampos position = in.tellg();

        if (position < 0 ||
            static_cast<uint64_t>(position) > file_size ||
            expected_bytes != file_size - static_cast<uint64_t>(position)) {
            set_error(error, "Quantized data size mismatch");
            return false;
        }

        result.data.resize(
            static_cast<size_t>(expected_bytes)
        );

        in.read(
            reinterpret_cast<char*>(result.data.data()),
            static_cast<std::streamsize>(result.data.size())
        );

        if (!in.good()) {
            set_error(error, "Truncated quantized data");
            return false;
        }

        if (!validate(result, error)) {
            return false;
        }

        tensor = std::move(result);
        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

} // namespace nm

#ifndef NANOMIND_QUANTIZATION_H
#define NANOMIND_QUANTIZATION_H

#include "tensor.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nm {

struct QuantizedTensor {
    std::vector<size_t> shape;
    uint8_t bits = 0;
    float scale = 1.0f;
    uint64_t original_elements = 0;
    std::vector<uint8_t> data;

    size_t storage_bytes() const {
        return data.size();
    }
};

class Quantization {
public:
    static bool quantize_int8(
        const Tensor& input,
        QuantizedTensor& output,
        std::string* error = nullptr
    );

    static bool quantize_int4(
        const Tensor& input,
        QuantizedTensor& output,
        std::string* error = nullptr
    );

    static bool dequantize(
        const QuantizedTensor& input,
        Tensor& output,
        std::string* error = nullptr
    );

    static bool save(
        const std::string& path,
        const QuantizedTensor& tensor,
        std::string* error = nullptr
    );

    static bool load(
        const std::string& path,
        QuantizedTensor& tensor,
        std::string* error = nullptr
    );

    static bool validate(
        const QuantizedTensor& tensor,
        std::string* error = nullptr
    );
};

}

#endif

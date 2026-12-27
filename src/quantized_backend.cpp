#include "quantized_backend.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

#if defined(NANOMIND_USE_NEON)
#include <arm_neon.h>
#endif

namespace nm {
namespace cpu {
namespace {

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

int read_int8(const QuantizedTensor& weights, size_t index) {
    const int raw = weights.data[index];
    return raw >= 128 ? raw - 256 : raw;
}

int read_int4(const QuantizedTensor& weights, size_t index) {
    const uint8_t packed = weights.data[index / 2];

    const uint8_t nibble = (index & 1U)
        ? static_cast<uint8_t>((packed >> 4) & 0x0F)
        : static_cast<uint8_t>(packed & 0x0F);

    return nibble >= 8
        ? static_cast<int>(nibble) - 16
        : static_cast<int>(nibble);
}

bool validate_inputs(
    const Tensor& input,
    const QuantizedTensor& weights,
    uint8_t expected_bits,
    std::string* error
) {
    if (input.ndim() != 2) {
        set_error(error, "Input must be a 2D tensor");
        return false;
    }

    if (!Quantization::validate(weights, error)) {
        return false;
    }

    if (weights.bits != expected_bits) {
        set_error(error, "Quantized weight bit width mismatch");
        return false;
    }

    if (weights.shape.size() != 2) {
        set_error(error, "Quantized weights must be 2D");
        return false;
    }

    if (input.shape()[1] != weights.shape[1]) {
        set_error(error, "Quantized matmul dimension mismatch");
        return false;
    }

    for (float value : input.data()) {
        if (!std::isfinite(value)) {
            set_error(error, "Input contains non-finite values");
            return false;
        }
    }

    return true;
}

template <typename ReadWeight>
double dot_scalar(
    const float* input,
    const QuantizedTensor& weights,
    size_t offset,
    size_t inner,
    ReadWeight read_weight
) {
    double sum = 0.0;

    for (size_t k = 0; k < inner; ++k) {
        sum += static_cast<double>(input[k]) *
               static_cast<double>(
                   read_weight(weights, offset + k)
               );
    }

    return sum;
}

#if defined(NANOMIND_USE_NEON)

// Membaca 8 bobot signed INT8 sekaligus.
// Input dan bobot diperlebar ke float32 untuk akumulasi SIMD.
float dot_neon_8(
    const float* input,
    const int8_t* weights
) {
    const int8x8_t q8 = vld1_s8(weights);

    const int16x8_t q16 = vmovl_s8(q8);

    const int32x4_t qlow = vmovl_s16(
        vget_low_s16(q16)
    );

    const int32x4_t qhigh = vmovl_s16(
        vget_high_s16(q16)
    );

    const float32x4_t wlow = vcvtq_f32_s32(qlow);
    const float32x4_t whigh = vcvtq_f32_s32(qhigh);

    const float32x4_t xlow = vld1q_f32(input);
    const float32x4_t xhigh = vld1q_f32(input + 4);

    float32x4_t low_acc = vmulq_f32(xlow, wlow);
    float32x4_t high_acc = vmulq_f32(xhigh, whigh);

    float low_values[4];
    float high_values[4];

    vst1q_f32(low_values, low_acc);
    vst1q_f32(high_values, high_acc);

    return
        low_values[0] + low_values[1] +
        low_values[2] + low_values[3] +
        high_values[0] + high_values[1] +
        high_values[2] + high_values[3];
}

float dot_int8_neon(
    const float* input,
    const QuantizedTensor& weights,
    size_t offset,
    size_t inner
) {
    float sum = 0.0f;
    size_t k = 0;

    const int8_t* qdata =
        reinterpret_cast<const int8_t*>(
            weights.data.data()
        ) + offset;

    for (; k + 8 <= inner; k += 8) {
        sum += dot_neon_8(
            input + k,
            qdata + k
        );
    }

    for (; k < inner; ++k) {
        const int raw = weights.data[offset + k];
        const int value = raw >= 128 ? raw - 256 : raw;

        sum += input[k] * static_cast<float>(value);
    }

    return sum;
}

float dot_int4_neon(
    const float* input,
    const QuantizedTensor& weights,
    size_t offset,
    size_t inner
) {
    float sum = 0.0f;
    size_t k = 0;

    int8_t unpacked[8];

    for (; k + 8 <= inner; k += 8) {
        for (size_t j = 0; j < 8; ++j) {
            unpacked[j] = static_cast<int8_t>(
                read_int4(weights, offset + k + j)
            );
        }

        sum += dot_neon_8(
            input + k,
            unpacked
        );
    }

    for (; k < inner; ++k) {
        sum += input[k] *
            static_cast<float>(
                read_int4(weights, offset + k)
            );
    }

    return sum;
}

#endif

template <typename ReadWeight>
bool matmul_quantized(
    const Tensor& input,
    const QuantizedTensor& weights,
    Tensor& output,
    ReadWeight read_weight,
    uint8_t bits,
    std::string* error
) {
#if defined(NANOMIND_USE_NEON)
    (void)read_weight;
#else
    (void)bits;
#endif

    const size_t rows = input.shape()[0];
    const size_t inner = input.shape()[1];
    const size_t cols = weights.shape[0];

    try {
        Tensor result({rows, cols}, 0.0f);

        const float scale = weights.scale;
        const float* input_data = input.data().data();

        for (size_t row = 0; row < rows; ++row) {
            const float* input_row =
                input_data + row * inner;

            for (size_t col = 0; col < cols; ++col) {
                const size_t offset = col * inner;

                double sum;

#if defined(NANOMIND_USE_NEON)
                if (bits == 8) {
                    sum = dot_int8_neon(
                        input_row,
                        weights,
                        offset,
                        inner
                    );
                } else {
                    sum = dot_int4_neon(
                        input_row,
                        weights,
                        offset,
                        inner
                    );
                }
#else
                sum = dot_scalar(
                    input_row,
                    weights,
                    offset,
                    inner,
                    read_weight
                );
#endif

                const double result_value = sum * scale;

                if (!std::isfinite(result_value) ||
                    std::fabs(result_value) >
                        std::numeric_limits<float>::max()) {
                    set_error(
                        error,
                        "Quantized matmul produced non-finite output"
                    );
                    return false;
                }

                result.at2d(row, col) =
                    static_cast<float>(result_value);
            }
        }

        output = std::move(result);

        if (error) {
            error->clear();
        }

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

}

bool matmul_int8(
    const Tensor& input,
    const QuantizedTensor& weights,
    Tensor& output,
    std::string* error
) {
    if (!validate_inputs(input, weights, 8, error)) {
        return false;
    }

    return matmul_quantized(
        input,
        weights,
        output,
        read_int8,
        8,
        error
    );
}

bool matmul_int4(
    const Tensor& input,
    const QuantizedTensor& weights,
    Tensor& output,
    std::string* error
) {
    if (!validate_inputs(input, weights, 4, error)) {
        return false;
    }

    return matmul_quantized(
        input,
        weights,
        output,
        read_int4,
        4,
        error
    );
}

}
}

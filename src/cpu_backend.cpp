#include "cpu_backend.h"

#include <algorithm>
#include <stdexcept>

#if defined(NANOMIND_USE_NEON)
#include <arm_neon.h>
#endif

namespace nm {
namespace cpu {

void matmul_f32(
    const float* a,
    const float* b,
    float* output,
    size_t rows,
    size_t inner,
    size_t cols
) {
    if (!a || !b || !output ||
        rows == 0 || inner == 0 || cols == 0) {
        throw std::invalid_argument("Invalid CPU matmul arguments");
    }

    std::fill(output, output + rows * cols, 0.0f);

    for (size_t i = 0; i < rows; ++i) {
        float* output_row = output + i * cols;

        for (size_t k = 0; k < inner; ++k) {
            const float value = a[i * inner + k];

            const float* b_row = b + k * cols;

#if defined(NANOMIND_USE_NEON)
            const float32x4_t multiplier = vdupq_n_f32(value);

            size_t j = 0;

            for (; j + 4 <= cols; j += 4) {
                float32x4_t acc = vld1q_f32(output_row + j);
                float32x4_t rhs = vld1q_f32(b_row + j);

                acc = vmlaq_f32(acc, rhs, multiplier);

                vst1q_f32(output_row + j, acc);
            }

            for (; j < cols; ++j) {
                output_row[j] += value * b_row[j];
            }
#else
            for (size_t j = 0; j < cols; ++j) {
                output_row[j] += value * b_row[j];
            }
#endif
        }
    }
}

const char* backend_name() {
#if defined(NANOMIND_USE_NEON)
    return "ARM NEON";
#else
    return "Portable C++";
#endif
}

bool neon_enabled() {
#if defined(NANOMIND_USE_NEON)
    return true;
#else
    return false;
#endif
}

} // namespace cpu
} // namespace nm

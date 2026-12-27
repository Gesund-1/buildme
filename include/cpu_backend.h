#ifndef NANOMIND_CPU_BACKEND_H
#define NANOMIND_CPU_BACKEND_H

#include <cstddef>

namespace nm {
namespace cpu {

void matmul_f32(
    const float* a,
    const float* b,
    float* output,
    size_t rows,
    size_t inner,
    size_t cols
);

const char* backend_name();
bool neon_enabled();

} // namespace cpu
} // namespace nm

#endif

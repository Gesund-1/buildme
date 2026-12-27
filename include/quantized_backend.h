#ifndef NANOMIND_QUANTIZED_BACKEND_H
#define NANOMIND_QUANTIZED_BACKEND_H

#include "quantization.h"
#include "tensor.h"

#include <string>

namespace nm {
namespace cpu {

bool matmul_int8(
    const Tensor& input,
    const QuantizedTensor& weights,
    Tensor& output,
    std::string* error = nullptr
);

bool matmul_int4(
    const Tensor& input,
    const QuantizedTensor& weights,
    Tensor& output,
    std::string* error = nullptr
);

}
}

#endif

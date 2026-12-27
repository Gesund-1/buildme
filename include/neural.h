
#ifndef NANOMIND_NEURAL_H
#define NANOMIND_NEURAL_H

#include "tensor.h"
#include <vector>
#include <cstddef>

namespace nm {

// Root Mean Square Normalization
Tensor rms_norm(
    const Tensor& input,
    const Tensor& weight,
    float epsilon = 1e-5f
);

// Token embedding lookup
Tensor embedding(
    const Tensor& table,
    const std::vector<size_t>& token_ids
);

// Rotary Positional Embedding
void apply_rope(
    Tensor& query,
    Tensor& key,
    size_t position_offset = 0,
    float theta = 10000.0f
);

// Additive causal attention mask
Tensor causal_mask(size_t sequence_length);

// Single-head scaled dot-product causal attention
Tensor scaled_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value
);

// SiLU activation
Tensor silu(const Tensor& input);

// SwiGLU feed-forward network
Tensor swiglu(
    const Tensor& input,
    const Tensor& gate_weight,
    const Tensor& up_weight,
    const Tensor& down_weight
);

} // namespace nm

#endif

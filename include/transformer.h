#ifndef NANOMIND_TRANSFORMER_H
#define NANOMIND_TRANSFORMER_H

#include "tensor.h"
#include "neural.h"

#include <vector>
#include <cstddef>

namespace nm {

class KVCache {
public:
    KVCache(
        size_t max_sequence,
        size_t kv_heads,
        size_t head_dim
    );

    void append(
        const Tensor& key,
        const Tensor& value
    );

    const Tensor& keys() const;
    const Tensor& values() const;

    size_t size() const;
    void clear();

private:
    size_t max_sequence_;
    size_t kv_heads_;
    size_t head_dim_;
    size_t size_;

    Tensor keys_;
    Tensor values_;
};

Tensor multi_head_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    size_t num_heads
);

Tensor grouped_query_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    size_t num_query_heads
);

Tensor attention_with_cache(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    KVCache& cache,
    size_t num_query_heads
);

struct TransformerWeights {
    Tensor attention_norm;
    Tensor ffn_norm;

    Tensor wq;
    Tensor wk;
    Tensor wv;
    Tensor wo;

    Tensor gate;
    Tensor up;
    Tensor down;
};

Tensor transformer_decoder_block(
    const Tensor& input,
    const TransformerWeights& weights,
    size_t num_heads,
    float epsilon = 1e-5f
);

}

#endif

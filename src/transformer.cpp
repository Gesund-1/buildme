#include "transformer.h"

#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace nm {

static Tensor linear(
    const Tensor& input,
    const Tensor& weight
) {
    if (input.ndim() != 2 ||
        weight.ndim() != 2 ||
        input.shape()[1] != weight.shape()[1]) {
        throw std::invalid_argument("Linear shape mismatch");
    }

    return matmul(input, transpose(weight));
}

static Tensor add_residual(
    const Tensor& a,
    const Tensor& b
) {
    if (a.shape() != b.shape()) {
        throw std::invalid_argument("Residual shape mismatch");
    }

    return add(a, b);
}

KVCache::KVCache(
    size_t max_sequence,
    size_t kv_heads,
    size_t head_dim
)
    : max_sequence_(max_sequence),
      kv_heads_(kv_heads),
      head_dim_(head_dim),
      size_(0),
      keys_({max_sequence, kv_heads * head_dim}, 0.0f),
      values_({max_sequence, kv_heads * head_dim}, 0.0f) {

    if (max_sequence == 0 ||
        kv_heads == 0 ||
        head_dim == 0) {
        throw std::invalid_argument("Invalid KV cache dimensions");
    }
}

void KVCache::append(
    const Tensor& key,
    const Tensor& value
) {
    if (key.ndim() != 2 ||
        value.ndim() != 2 ||
        key.shape() != value.shape() ||
        key.shape()[1] != kv_heads_ * head_dim_) {
        throw std::invalid_argument("KV cache shape mismatch");
    }

    const size_t count = key.shape()[0];

    if (count > max_sequence_ - size_) {
        throw std::runtime_error("KV cache capacity exceeded");
    }

    const size_t width = kv_heads_ * head_dim_;
    const size_t element_count = count * width;
    const size_t destination_offset = size_ * width;

    std::copy_n(
        key.data().data(),
        element_count,
        keys_.mutable_data() + destination_offset
    );

    std::copy_n(
        value.data().data(),
        element_count,
        values_.mutable_data() + destination_offset
    );

    size_ += count;
}

const Tensor& KVCache::keys() const {
    return keys_;
}

const Tensor& KVCache::values() const {
    return values_;
}

size_t KVCache::size() const {
    return size_;
}

void KVCache::clear() {
    size_ = 0;
}

Tensor multi_head_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    size_t num_heads
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        value.ndim() != 2 ||
        num_heads == 0 ||
        query.shape() != key.shape() ||
        key.shape() != value.shape()) {
        throw std::invalid_argument("Invalid MHA dimensions");
    }

    size_t sequence = query.shape()[0];
    size_t hidden = query.shape()[1];

    if (hidden % num_heads != 0) {
        throw std::invalid_argument("Hidden size must divide heads");
    }

    size_t head_dim = hidden / num_heads;

    Tensor output({sequence, hidden}, 0.0f);

    for (size_t h = 0; h < num_heads; ++h) {
        Tensor q({sequence, head_dim});
        Tensor k({sequence, head_dim});
        Tensor v({sequence, head_dim});

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                size_t index = h * head_dim + d;

                q.at2d(i, d) = query.at2d(i, index);
                k.at2d(i, d) = key.at2d(i, index);
                v.at2d(i, d) = value.at2d(i, index);
            }
        }

        Tensor result = scaled_attention(q, k, v);

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                output.at2d(i, h * head_dim + d) =
                    result.at2d(i, d);
            }
        }
    }

    return output;
}

Tensor grouped_query_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    size_t num_query_heads
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        value.ndim() != 2 ||
        num_query_heads == 0 ||
        query.shape()[0] != key.shape()[0] ||
        key.shape() != value.shape() ||
        query.shape()[1] % num_query_heads != 0 ||
        key.shape()[1] == 0) {
        throw std::invalid_argument("Invalid GQA dimensions");
    }

    size_t sequence = query.shape()[0];
    size_t hidden = query.shape()[1];
    size_t kv_hidden = key.shape()[1];

    size_t head_dim = hidden / num_query_heads;

    if (kv_hidden % head_dim != 0) {
        throw std::invalid_argument("Invalid KV head dimension");
    }

    size_t kv_heads = kv_hidden / head_dim;

    if (kv_heads == 0 ||
        num_query_heads % kv_heads != 0) {
        throw std::invalid_argument("Invalid GQA head grouping");
    }

    size_t group_size = num_query_heads / kv_heads;

    Tensor output({sequence, hidden}, 0.0f);

    for (size_t h = 0; h < num_query_heads; ++h) {
        size_t kv_head = h / group_size;

        Tensor q({sequence, head_dim});
        Tensor k({sequence, head_dim});
        Tensor v({sequence, head_dim});

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                q.at2d(i, d) =
                    query.at2d(i, h * head_dim + d);

                k.at2d(i, d) =
                    key.at2d(i, kv_head * head_dim + d);

                v.at2d(i, d) =
                    value.at2d(i, kv_head * head_dim + d);
            }
        }

        Tensor result = scaled_attention(q, k, v);

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                output.at2d(i, h * head_dim + d) =
                    result.at2d(i, d);
            }
        }
    }

    return output;
}

Tensor attention_with_cache(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    KVCache& cache,
    size_t num_query_heads
) {
    cache.append(key, value);

    size_t sequence = query.shape()[0];
    size_t hidden = query.shape()[1];

    if (sequence == 0 ||
        hidden % num_query_heads != 0) {
        throw std::invalid_argument("Invalid cached attention query");
    }

    size_t head_dim = hidden / num_query_heads;
    size_t kv_heads = cache.keys().shape()[1] / head_dim;

    if (kv_heads == 0 ||
        num_query_heads % kv_heads != 0) {
        throw std::invalid_argument("Invalid cached GQA dimensions");
    }

    size_t group_size = num_query_heads / kv_heads;

    Tensor output({sequence, hidden}, 0.0f);

    for (size_t h = 0; h < num_query_heads; ++h) {
        size_t kv_head = h / group_size;

        Tensor q({sequence, head_dim});
        Tensor k({cache.size(), head_dim});
        Tensor v({cache.size(), head_dim});

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                q.at2d(i, d) =
                    query.at2d(i, h * head_dim + d);
            }
        }

        for (size_t i = 0; i < cache.size(); ++i) {
            for (size_t d = 0; d < head_dim; ++d) {
                k.at2d(i, d) =
                    cache.keys().at2d(i, kv_head * head_dim + d);

                v.at2d(i, d) =
                    cache.values().at2d(i, kv_head * head_dim + d);
            }
        }

        Tensor scores({sequence, cache.size()}, -1e9f);

        float scale = 1.0f / std::sqrt(
            static_cast<float>(head_dim)
        );

        size_t query_start = cache.size() - sequence;

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t j = 0; j <= query_start + i; ++j) {
                float sum = 0.0f;

                for (size_t d = 0; d < head_dim; ++d) {
                    sum += q.at2d(i, d) * k.at2d(j, d);
                }

                scores.at2d(i, j) = sum * scale;
            }
        }

        Tensor probabilities = softmax(scores);

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t j = 0; j <= query_start + i; ++j) {
                for (size_t d = 0; d < head_dim; ++d) {
                    output.at2d(i, h * head_dim + d) +=
                        probabilities.at2d(i, j) * v.at2d(j, d);
                }
            }
        }
    }

    return output;
}

Tensor transformer_decoder_block(
    const Tensor& input,
    const TransformerWeights& weights,
    size_t num_heads,
    float epsilon
) {
    Tensor normalized = rms_norm(
        input,
        weights.attention_norm,
        epsilon
    );

    Tensor q = linear(normalized, weights.wq);
    Tensor k = linear(normalized, weights.wk);
    Tensor v = linear(normalized, weights.wv);

    Tensor attention = multi_head_attention(
        q, k, v, num_heads
    );

    Tensor projected = linear(
        attention,
        weights.wo
    );

    Tensor residual = add_residual(
        input,
        projected
    );

    Tensor ffn_input = rms_norm(
        residual,
        weights.ffn_norm,
        epsilon
    );

    Tensor ffn = swiglu(
        ffn_input,
        weights.gate,
        weights.up,
        weights.down
    );

    return add_residual(
        residual,
        ffn
    );
}

}

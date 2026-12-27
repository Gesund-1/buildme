#include "model_runner.h"

#include "neural.h"
#include "quantized_backend.h"

#include <cmath>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace nm {
namespace {

void set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
}

bool finite_tensor(const Tensor& tensor) {
    for (float value : tensor.data()) {
        if (!std::isfinite(value)) {
            return false;
        }
    }
    return true;
}

bool same_config(const ModelConfig& a, const ModelConfig& b) {
    return
        a.vocab_size == b.vocab_size &&
        a.hidden_size == b.hidden_size &&
        a.num_layers == b.num_layers &&
        a.num_heads == b.num_heads &&
        a.num_kv_heads == b.num_kv_heads &&
        a.intermediate_size == b.intermediate_size &&
        a.context_length == b.context_length &&
        a.rope_theta == b.rope_theta &&
        a.rms_norm_epsilon == b.rms_norm_epsilon &&
        a.rope_layout == b.rope_layout;
}

Tensor linear(
    const Tensor& input,
    const Tensor& weights
) {
    if (input.ndim() != 2 ||
        weights.ndim() != 2 ||
        input.shape()[1] != weights.shape()[1]) {
        throw std::invalid_argument("Linear projection shape mismatch");
    }

    return matmul(input, transpose(weights));
}

Tensor quantized_matmul(
    const Tensor& input,
    const std::string& name,
    const std::map<std::string, Tensor>& tensors,
    const std::map<std::string, QuantizedTensor>& quantized_tensors
) {
    auto quantized = quantized_tensors.find(name);
    if (quantized != quantized_tensors.end()) {
        Tensor output({1, 1}, 0.0f);
        std::string error;
        bool ok = quantized->second.bits == 8
            ? cpu::matmul_int8(input, quantized->second, output, &error)
            : cpu::matmul_int4(input, quantized->second, output, &error);
        if (!ok) {
            throw std::runtime_error("Quantized matmul failed for " + name + ": " + error);
        }
        return output;
    }

    auto full = tensors.find(name);
    if (full == tensors.end()) {
        throw std::runtime_error("Missing model weight: " + name);
    }
    return matmul(input, full->second);
}

Tensor quantized_linear(
    const Tensor& input,
    const std::string& name,
    const std::map<std::string, Tensor>& tensors,
    const std::map<std::string, QuantizedTensor>& quantized_tensors
) {
    auto quantized = quantized_tensors.find(name);
    if (quantized != quantized_tensors.end()) {
        Tensor output({1, 1}, 0.0f);
        std::string error;
        bool ok = quantized->second.bits == 8
            ? cpu::matmul_int8(input, quantized->second, output, &error)
            : cpu::matmul_int4(input, quantized->second, output, &error);
        if (!ok) {
            throw std::runtime_error("Quantized linear failed for " + name + ": " + error);
        }
        return output;
    }

    auto full = tensors.find(name);
    if (full == tensors.end()) {
        throw std::runtime_error("Missing model weight: " + name);
    }
    return linear(input, full->second);
}

Tensor quantized_embedding(
    const std::vector<size_t>& token_ids,
    const QuantizedTensor& weights
) {
    if (weights.shape.size() != 2) {
        throw std::invalid_argument("Quantized embedding must be 2D");
    }
    const size_t vocabulary = weights.shape[0];
    const size_t hidden = weights.shape[1];
    Tensor output({token_ids.size(), hidden}, 0.0f);
    for (size_t row = 0; row < token_ids.size(); ++row) {
        if (token_ids[row] >= vocabulary) {
            throw std::out_of_range("Embedding token outside vocabulary");
        }
        const size_t offset = token_ids[row] * hidden;
        for (size_t column = 0; column < hidden; ++column) {
            const size_t index = offset + column;
            int value = 0;
            if (weights.bits == 8) {
                const int raw = weights.data[index];
                value = raw >= 128 ? raw - 256 : raw;
            } else {
                const uint8_t packed = weights.data[index / 2];
                const uint8_t nibble = (index & 1U)
                    ? static_cast<uint8_t>((packed >> 4) & 0x0F)
                    : static_cast<uint8_t>(packed & 0x0F);
                value = nibble >= 8 ? static_cast<int>(nibble) - 16 : nibble;
            }
            output.at2d(row, column) = static_cast<float>(value) * weights.scale;
        }
    }
    return output;
}

Tensor model_embedding(
    const std::vector<size_t>& token_ids,
    const std::map<std::string, Tensor>& tensors,
    const std::map<std::string, QuantizedTensor>& quantized_tensors
) {
    auto q = quantized_tensors.find("tok_embeddings.weight");
    if (q != quantized_tensors.end()) {
        return quantized_embedding(token_ids, q->second);
    }
    auto fp = tensors.find("tok_embeddings.weight");
    if (fp == tensors.end()) {
        throw std::runtime_error("Missing token embedding weight");
    }
    return embedding(fp->second, token_ids);
}

Tensor residual_add(
    const Tensor& a,
    const Tensor& b
) {
    if (a.shape() != b.shape()) {
        throw std::invalid_argument("Residual shape mismatch");
    }

    return add(a, b);
}

void apply_rope_heads(
    Tensor& query,
    Tensor& key,
    size_t query_heads,
    size_t kv_heads,
    size_t head_dim,
    size_t position_offset,
    double theta,
    uint32_t layout
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        query.shape()[0] != key.shape()[0] ||
        query_heads == 0 ||
        kv_heads == 0 ||
        head_dim == 0 ||
        head_dim % 2 != 0 ||
        query.shape()[1] != query_heads * head_dim ||
        key.shape()[1] != kv_heads * head_dim ||
        !std::isfinite(theta) ||
        theta <= 0.0 ||
        layout > 1) {
        throw std::invalid_argument("Invalid GQA RoPE configuration");
    }

    const size_t sequence = query.shape()[0];
    const size_t half_dim = head_dim / 2;

    if (sequence > 0 &&
        position_offset > std::numeric_limits<size_t>::max() - (sequence - 1)) {
        throw std::overflow_error("RoPE position overflow");
    }

    auto rotate = [&](Tensor& tensor, size_t heads, size_t position) {
        for (size_t head = 0; head < heads; ++head) {
            for (size_t pair = 0; pair < half_dim; ++pair) {
                const size_t first =
                    layout == 0 ? pair * 2 : pair;
                const size_t second =
                    layout == 0 ? pair * 2 + 1 : pair + half_dim;

                const double exponent =
                    (2.0 * static_cast<double>(pair)) /
                    static_cast<double>(head_dim);

                const double frequency = std::pow(theta, -exponent);
                const double angle =
                    static_cast<double>(position) * frequency;

                const float cosine = static_cast<float>(std::cos(angle));
                const float sine = static_cast<float>(std::sin(angle));

                const size_t base = head * head_dim;
                const float x0 = tensor.at2d(position - position_offset, base + first);
                const float x1 = tensor.at2d(position - position_offset, base + second);

                tensor.at2d(position - position_offset, base + first) =
                    x0 * cosine - x1 * sine;
                tensor.at2d(position - position_offset, base + second) =
                    x0 * sine + x1 * cosine;
            }
        }
    };

    for (size_t position = 0; position < sequence; ++position) {
        const size_t absolute_position = position_offset + position;

        // rotate() uses the sequence-relative row and absolute RoPE position.
        auto rotate_row = [&](Tensor& tensor, size_t heads) {
            for (size_t head = 0; head < heads; ++head) {
                for (size_t pair = 0; pair < half_dim; ++pair) {
                    const size_t first =
                        layout == 0 ? pair * 2 : pair;
                    const size_t second =
                        layout == 0 ? pair * 2 + 1 : pair + half_dim;

                    const double exponent =
                        (2.0 * static_cast<double>(pair)) /
                        static_cast<double>(head_dim);
                    const double frequency = std::pow(theta, -exponent);
                    const double angle =
                        static_cast<double>(absolute_position) * frequency;

                    const float cosine = static_cast<float>(std::cos(angle));
                    const float sine = static_cast<float>(std::sin(angle));
                    const size_t base = head * head_dim;

                    const float x0 = tensor.at2d(position, base + first);
                    const float x1 = tensor.at2d(position, base + second);

                    tensor.at2d(position, base + first) =
                        x0 * cosine - x1 * sine;
                    tensor.at2d(position, base + second) =
                        x0 * sine + x1 * cosine;
                }
            }
        };

        rotate_row(query, query_heads);
        rotate_row(key, kv_heads);
    }
}

Tensor gqa_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value,
    size_t query_heads,
    size_t kv_heads,
    size_t head_dim
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        value.ndim() != 2 ||
        query.shape()[0] != key.shape()[0] ||
        key.shape() != value.shape() ||
        query.shape()[1] != query_heads * head_dim ||
        key.shape()[1] != kv_heads * head_dim ||
        query_heads == 0 ||
        kv_heads == 0 ||
        head_dim == 0 ||
        query_heads % kv_heads != 0) {
        throw std::invalid_argument("Invalid GQA attention dimensions");
    }

    const size_t sequence = query.shape()[0];
    const size_t group_size = query_heads / kv_heads;

    Tensor output(
        {sequence, query_heads * head_dim},
        0.0f
    );

    const float scale = 1.0f / std::sqrt(
        static_cast<float>(head_dim)
    );

    for (size_t head = 0; head < query_heads; ++head) {
        const size_t kv_head = head / group_size;

        Tensor scores({sequence, sequence}, -1e9f);

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t j = 0; j <= i; ++j) {
                double sum = 0.0;

                for (size_t d = 0; d < head_dim; ++d) {
                    sum +=
                        static_cast<double>(
                            query.at2d(i, head * head_dim + d)
                        ) *
                        key.at2d(j, kv_head * head_dim + d);
                }

                scores.at2d(i, j) =
                    static_cast<float>(sum) * scale;
            }
        }

        Tensor probabilities = softmax(scores);

        for (size_t i = 0; i < sequence; ++i) {
            for (size_t j = 0; j <= i; ++j) {
                const float probability =
                    probabilities.at2d(i, j);

                for (size_t d = 0; d < head_dim; ++d) {
                    output.at2d(
                        i,
                        head * head_dim + d
                    ) += probability *
                        value.at2d(j, kv_head * head_dim + d);
                }
            }
        }
    }

    return output;
}

Tensor cached_gqa_attention(
    const Tensor& query,
    const KVCache& cache,
    size_t query_heads,
    size_t kv_heads,
    size_t head_dim,
    size_t query_start,
    std::vector<float>& scores,
    std::vector<float>& probabilities
) {
    if (query.ndim() != 2 ||
        query_heads == 0 ||
        kv_heads == 0 ||
        head_dim == 0 ||
        query_heads % kv_heads != 0 ||
        query.shape()[1] != query_heads * head_dim ||
        cache.size() == 0 ||
        cache.keys().shape()[1] != kv_heads * head_dim ||
        cache.values().shape()[1] != kv_heads * head_dim ||
        query_start + query.shape()[0] != cache.size()) {
        throw std::invalid_argument("Invalid cached GQA dimensions");
    }

    const size_t sequence = query.shape()[0];
    const size_t group_size = query_heads / kv_heads;
    const size_t cache_length = cache.size();
    const size_t kv_width = kv_heads * head_dim;
    const size_t query_width = query_heads * head_dim;

    const float scale = 1.0f / std::sqrt(
        static_cast<float>(head_dim)
    );

    const float* query_data = query.data().data();
    const float* key_data = cache.keys().data().data();
    const float* value_data = cache.values().data().data();

    Tensor output({sequence, query_width}, 0.0f);
    float* output_data = output.mutable_data();

    scores.resize(cache_length);
    probabilities.resize(cache_length);

    for (size_t head = 0; head < query_heads; ++head) {
        const size_t kv_head = head / group_size;
        const size_t query_offset = head * head_dim;
        const size_t kv_offset = kv_head * head_dim;

        for (size_t i = 0; i < sequence; ++i) {
            const size_t last_allowed = query_start + i;
            const float* q = query_data + i * query_width
                           + query_offset;

            std::fill(scores.begin(), scores.end(), -1e9f);

            float max_score = -1e9f;

            for (size_t j = 0; j <= last_allowed; ++j) {
                const float* k = key_data + j * kv_width
                               + kv_offset;

                double sum = 0.0;

                for (size_t d = 0; d < head_dim; ++d) {
                    sum += static_cast<double>(q[d]) * k[d];
                }

                const float score = static_cast<float>(sum) * scale;
                scores[j] = score;

                if (score > max_score) {
                    max_score = score;
                }
            }

            double denominator = 0.0;

            for (size_t j = 0; j <= last_allowed; ++j) {
                const float probability =
                    std::exp(scores[j] - max_score);

                probabilities[j] = probability;
                denominator += probability;
            }

            if (!(denominator > 0.0) ||
                !std::isfinite(denominator)) {
                throw std::runtime_error(
                    "Invalid cached attention normalization"
                );
            }

            const float inverse_denominator =
                static_cast<float>(1.0 / denominator);

            float* out = output_data + i * query_width
                       + query_offset;

            for (size_t j = 0; j <= last_allowed; ++j) {
                const float probability =
                    probabilities[j] * inverse_denominator;

                const float* v = value_data + j * kv_width
                               + kv_offset;

                for (size_t d = 0; d < head_dim; ++d) {
                    out[d] += probability * v[d];
                }
            }
        }
    }

    return output;
}

Tensor run_decoder_layer(
    const Tensor& input,
    const std::map<std::string, Tensor>& tensors,
    const std::map<std::string, QuantizedTensor>& quantized_tensors,
    size_t layer_index,
    const ModelConfig& config,
    KVCache* cache,
    size_t position_offset,
    std::vector<float>* attention_scores = nullptr,
    std::vector<float>* attention_probabilities = nullptr
) {
    const std::string prefix =
        "layers." + std::to_string(layer_index) + ".";

    auto get = [&](const std::string& suffix) -> const Tensor& {
        auto it = tensors.find(prefix + suffix);

        if (it == tensors.end()) {
            throw std::runtime_error(
                "Missing layer tensor: " + prefix + suffix
            );
        }

        return it->second;
    };

    const size_t hidden = config.hidden_size;
    const size_t head_dim = hidden / config.num_heads;
    const size_t kv_hidden = config.num_kv_heads * head_dim;

    Tensor normalized = rms_norm(
        input,
        get("attention_norm.weight"),
        config.rms_norm_epsilon
    );

    Tensor query = quantized_linear(
        normalized, prefix + "attention.wq.weight", tensors, quantized_tensors
    );

    Tensor key = quantized_linear(
        normalized, prefix + "attention.wk.weight", tensors, quantized_tensors
    );

    Tensor value = quantized_linear(
        normalized, prefix + "attention.wv.weight", tensors, quantized_tensors
    );

    if (query.shape()[1] != hidden ||
        key.shape()[1] != kv_hidden ||
        value.shape()[1] != kv_hidden) {
        throw std::runtime_error("Invalid Q/K/V projection dimensions");
    }

    apply_rope_heads(
        query,
        key,
        config.num_heads,
        config.num_kv_heads,
        head_dim,
        position_offset,
        config.rope_theta,
        config.rope_layout
    );

    Tensor attention({input.shape()[0], config.hidden_size}, 0.0f);

    if (cache) {
        const size_t query_start = cache->size();

        cache->append(key, value);

        if (!attention_scores || !attention_probabilities) {
            throw std::invalid_argument(
                "Cached attention buffers are required"
            );
        }

        attention = cached_gqa_attention(
            query,
            *cache,
            config.num_heads,
            config.num_kv_heads,
            head_dim,
            query_start,
            *attention_scores,
            *attention_probabilities
        );
    } else {
        attention = gqa_attention(
            query,
            key,
            value,
            config.num_heads,
            config.num_kv_heads,
            head_dim
        );
    }

    Tensor projected = quantized_linear(
        attention, prefix + "attention.wo.weight", tensors, quantized_tensors
    );

    Tensor residual = residual_add(
        input,
        projected
    );

    Tensor ffn_input = rms_norm(
        residual,
        get("ffn_norm.weight"),
        config.rms_norm_epsilon
    );

    Tensor gate = quantized_matmul(
        ffn_input, prefix + "feed_forward.w1.weight", tensors, quantized_tensors
    );

    Tensor up = quantized_matmul(
        ffn_input, prefix + "feed_forward.w3.weight", tensors, quantized_tensors
    );

    gate = silu(gate);

    Tensor activated = multiply(gate, up);

    Tensor ffn = quantized_matmul(
        activated, prefix + "feed_forward.w2.weight", tensors, quantized_tensors
    );

    return residual_add(residual, ffn);
}

bool calculate_logits(
    const Tensor& hidden,
    const ModelConfig& config,
    const std::map<std::string, Tensor>& tensors,
    const std::map<std::string, QuantizedTensor>& quantized_tensors,
    std::vector<float>& logits,
    std::string* error
) {
    Tensor normalized = rms_norm(
        hidden,
        tensors.at("norm.weight"),
        config.rms_norm_epsilon
    );

    const bool has_output_weight =
        tensors.count("output.weight") != 0 ||
        quantized_tensors.count("output.weight") != 0;

    const std::string& output_name = has_output_weight
        ? std::string("output.weight")
        : std::string("tok_embeddings.weight");

    Tensor output = quantized_linear(
        normalized, output_name, tensors, quantized_tensors
    );

    const size_t last = output.shape()[0] - 1;

    std::vector<float> result(config.vocab_size);

    for (size_t i = 0; i < config.vocab_size; ++i) {
        const float value = output.at2d(last, i);

        if (!std::isfinite(value)) {
            set_error(error, "Model produced non-finite logits");
            return false;
        }

        result[i] = value;
    }

    logits = std::move(result);
    return true;
}

} // namespace

ModelRunnerState::ModelRunnerState()
    : processed_tokens_(0),
      initialized_(false) {
}

void ModelRunnerState::reset() {
    for (auto& cache : caches_) {
        cache.clear();
    }

    processed_tokens_ = 0;
}

size_t ModelRunnerState::processed_tokens() const {
    return processed_tokens_;
}

bool ModelRunnerState::initialized() const {
    return initialized_;
}

ModelRunner::ModelRunner()
    : ready_(false) {
}

bool ModelRunner::load(
    const std::string& path,
    std::string* error
) {
    ModelConfig new_config;
    std::vector<ModelTensor> loaded;

    if (!ModelLoader::load(path, new_config, loaded, error)) {
        return false;
    }

    return initialize(new_config, loaded, error);
}

bool ModelRunner::load_quantized(
    const std::string& path,
    std::string* error
) {
    ModelConfig loaded_config;
    std::vector<ModelTensor> float_tensors;
    std::vector<ModelQuantizedTensor> quantized_tensors;
    if (!ModelLoader::load_quantized(
            path, loaded_config, float_tensors, quantized_tensors, error)) {
        return false;
    }
    std::vector<std::pair<std::string, QuantizedTensor>> pairs;
    pairs.reserve(quantized_tensors.size());
    for (auto& item : quantized_tensors) {
        pairs.emplace_back(item.name, std::move(item.value));
    }
    return initialize_quantized(loaded_config, float_tensors, pairs, error);
}

bool ModelRunner::initialize(
    const ModelConfig& config,
    const std::vector<ModelTensor>& tensors,
    std::string* error
) {
    ready_ = false;

    if (!ModelLoader::validate_config(config, error)) {
        return false;
    }

    const size_t hidden = config.hidden_size;

    if (hidden % config.num_heads != 0) {
        set_error(error, "Hidden size must divide query heads");
        return false;
    }

    const size_t head_dim = hidden / config.num_heads;

    if (head_dim % 2 != 0) {
        set_error(error, "RoPE requires an even head dimension");
        return false;
    }

    const size_t kv_hidden =
        config.num_kv_heads * head_dim;

    std::map<std::string, Tensor> new_tensors;

    for (const auto& item : tensors) {
        if (!new_tensors.emplace(item.name, item.value).second) {
            set_error(error, "Duplicate model tensor: " + item.name);
            return false;
        }

        if (!finite_tensor(item.value)) {
            set_error(error, "Non-finite model tensor: " + item.name);
            return false;
        }
    }

    auto require_shape = [&](const std::string& name,
                             const std::vector<size_t>& expected) {
        auto it = new_tensors.find(name);

        if (it == new_tensors.end()) {
            set_error(error, "Missing required tensor: " + name);
            return false;
        }

        if (it->second.shape() != expected) {
            set_error(error, "Invalid tensor shape: " + name);
            return false;
        }

        return true;
    };

    if (!require_shape(
            "tok_embeddings.weight",
            {config.vocab_size, hidden})) {
        return false;
    }

    if (!require_shape("norm.weight", {hidden})) {
        return false;
    }

    // output.weight is optional when token embeddings are tied.
    auto output_it = new_tensors.find("output.weight");
    if (output_it != new_tensors.end() &&
        output_it->second.shape() !=
            std::vector<size_t>{config.vocab_size, hidden}) {
        set_error(error, "Invalid tensor shape: output.weight");
        return false;
    }

    for (size_t layer = 0; layer < config.num_layers; ++layer) {
        const std::string prefix =
            "layers." + std::to_string(layer) + ".";

        if (!require_shape(
                prefix + "attention_norm.weight",
                {hidden}) ||
            !require_shape(
                prefix + "attention.wq.weight",
                {hidden, hidden}) ||
            !require_shape(
                prefix + "attention.wk.weight",
                {kv_hidden, hidden}) ||
            !require_shape(
                prefix + "attention.wv.weight",
                {kv_hidden, hidden}) ||
            !require_shape(
                prefix + "attention.wo.weight",
                {hidden, hidden}) ||
            !require_shape(
                prefix + "ffn_norm.weight",
                {hidden}) ||
            !require_shape(
                prefix + "feed_forward.w1.weight",
                {hidden, config.intermediate_size}) ||
            !require_shape(
                prefix + "feed_forward.w3.weight",
                {hidden, config.intermediate_size}) ||
            !require_shape(
                prefix + "feed_forward.w2.weight",
                {config.intermediate_size, hidden})) {
            return false;
        }
    }

    config_ = config;
    tensors_ = std::move(new_tensors);
    quantized_tensors_.clear();
    ready_ = true;

    if (error) {
        error->clear();
    }

    return true;
}

bool ModelRunner::initialize_quantized(
    const ModelConfig& config,
    const std::vector<ModelTensor>& float_tensors,
    const std::vector<std::pair<std::string, QuantizedTensor>>& quantized_tensors,
    std::string* error
) {
    ready_ = false;

    if (!ModelLoader::validate_config(config, error)) {
        return false;
    }

    const size_t hidden = config.hidden_size;
    if (hidden % config.num_heads != 0) {
        set_error(error, "Hidden size must divide query heads");
        return false;
    }

    const size_t head_dim = hidden / config.num_heads;
    if (head_dim % 2 != 0) {
        set_error(error, "RoPE requires an even head dimension");
        return false;
    }

    const size_t kv_hidden = config.num_kv_heads * head_dim;
    std::map<std::string, Tensor> new_float;
    std::map<std::string, QuantizedTensor> new_quantized;

    for (const auto& item : float_tensors) {
        if (!new_float.emplace(item.name, item.value).second) {
            set_error(error, "Duplicate model tensor: " + item.name);
            return false;
        }
        if (!finite_tensor(item.value)) {
            set_error(error, "Non-finite model tensor: " + item.name);
            return false;
        }
    }

    for (const auto& item : quantized_tensors) {
        if (new_float.count(item.first) != 0 ||
            !new_quantized.emplace(item.first, item.second).second) {
            set_error(error, "Duplicate model tensor: " + item.first);
            return false;
        }
        if (!Quantization::validate(item.second, error)) {
            if (error && !error->empty()) {
                *error = item.first + ": " + *error;
            }
            return false;
        }
        if (item.second.bits != 8 && item.second.bits != 4) {
            set_error(error, "Only INT8 and INT4 weights are supported");
            return false;
        }
    }

    auto require_float = [&](const std::string& name,
                             const std::vector<size_t>& expected) {
        auto it = new_float.find(name);
        if (it == new_float.end()) {
            set_error(error, "Missing required FP32 tensor: " + name);
            return false;
        }
        if (it->second.shape() != expected) {
            set_error(error, "Invalid tensor shape: " + name);
            return false;
        }
        return true;
    };

    auto require_weight = [&](const std::string& name,
                              const std::vector<size_t>& fp_shape,
                              const std::vector<size_t>& q_shape) {
        auto fit = new_float.find(name);
        auto qit = new_quantized.find(name);
        if ((fit == new_float.end()) == (qit == new_quantized.end())) {
            set_error(error, "Weight must exist exactly once as FP32 or quantized: " + name);
            return false;
        }
        if (fit != new_float.end()) {
            if (fit->second.shape() != fp_shape) {
                set_error(error, "Invalid tensor shape: " + name);
                return false;
            }
        } else if (qit->second.shape != q_shape) {
            set_error(error, "Invalid quantized tensor shape: " + name);
            return false;
        }
        return true;
    };

    if (!require_float("norm.weight", {hidden}) ||
        !require_weight("tok_embeddings.weight", {config.vocab_size, hidden},
                        {config.vocab_size, hidden})) {
        return false;
    }

    const bool has_output_weight =
        new_float.count("output.weight") != 0 ||
        new_quantized.count("output.weight") != 0;

    if (has_output_weight &&
        !require_weight("output.weight", {config.vocab_size, hidden},
                        {config.vocab_size, hidden})) {
        return false;
    }

    for (size_t layer = 0; layer < config.num_layers; ++layer) {
        const std::string prefix = "layers." + std::to_string(layer) + ".";
        if (!require_float(prefix + "attention_norm.weight", {hidden}) ||
            !require_float(prefix + "ffn_norm.weight", {hidden}) ||
            !require_weight(prefix + "attention.wq.weight", {hidden, hidden},
                            {hidden, hidden}) ||
            !require_weight(prefix + "attention.wk.weight", {kv_hidden, hidden},
                            {kv_hidden, hidden}) ||
            !require_weight(prefix + "attention.wv.weight", {kv_hidden, hidden},
                            {kv_hidden, hidden}) ||
            !require_weight(prefix + "attention.wo.weight", {hidden, hidden},
                            {hidden, hidden}) ||
            // W1/W3 are stored transposed in quantized form for direct X * W^T.
            !require_weight(prefix + "feed_forward.w1.weight",
                            {hidden, config.intermediate_size},
                            {config.intermediate_size, hidden}) ||
            !require_weight(prefix + "feed_forward.w3.weight",
                            {hidden, config.intermediate_size},
                            {config.intermediate_size, hidden}) ||
            !require_weight(prefix + "feed_forward.w2.weight",
                            {config.intermediate_size, hidden},
                            {hidden, config.intermediate_size})) {
            return false;
        }
    }

    // Reject unknown entries: a typo must never silently discard model data.
    const size_t expected_without_output =
        2 + config.num_layers * 9;

    const size_t expected_total =
        expected_without_output + (has_output_weight ? 1 : 0);

    if (new_float.size() + new_quantized.size() != expected_total) {
        set_error(error, "Unexpected or missing model tensor entries");
        return false;
    }

    config_ = config;
    tensors_ = std::move(new_float);
    quantized_tensors_ = std::move(new_quantized);
    ready_ = true;
    if (error) error->clear();
    return true;
}

const Tensor& ModelRunner::weight(
    const std::string& name
) const {
    auto it = tensors_.find(name);

    if (it == tensors_.end()) {
        throw std::runtime_error("Missing model weight: " + name);
    }

    return it->second;
}

bool ModelRunner::forward(
    const std::vector<int>& context,
    std::vector<float>& logits,
    std::string* error
) const {
    if (!ready_) {
        set_error(error, "ModelRunner is not initialized");
        return false;
    }

    if (context.empty()) {
        set_error(error, "Input context cannot be empty");
        return false;
    }

    if (context.size() > config_.context_length) {
        set_error(error, "Input exceeds model context length");
        return false;
    }

    try {
        std::vector<size_t> token_ids;
        token_ids.reserve(context.size());

        for (int token : context) {
            if (token < 0 ||
                static_cast<uint32_t>(token) >= config_.vocab_size) {
                set_error(error, "Token ID outside model vocabulary");
                return false;
            }

            token_ids.push_back(static_cast<size_t>(token));
        }

        Tensor hidden = model_embedding(token_ids, tensors_, quantized_tensors_);

        for (size_t layer = 0; layer < config_.num_layers; ++layer) {
            hidden = run_decoder_layer(
                hidden,
                tensors_,
                quantized_tensors_,
                layer,
                config_,
                nullptr,
                0
            );
        }

        if (!calculate_logits(
                hidden, config_, tensors_, quantized_tensors_, logits, error)) {
            return false;
        }

        if (error) {
            error->clear();
        }

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

bool ModelRunner::create_state(
    ModelRunnerState& state,
    std::string* error
) const {
    if (!ready_) {
        set_error(error, "ModelRunner is not initialized");
        return false;
    }

    try {
        ModelRunnerState fresh;

        const size_t head_dim =
            config_.hidden_size / config_.num_heads;

        fresh.caches_.reserve(config_.num_layers);

        for (size_t layer = 0; layer < config_.num_layers; ++layer) {
            fresh.caches_.emplace_back(
                config_.context_length,
                config_.num_kv_heads,
                head_dim
            );
        }

        fresh.config_ = config_;
        fresh.initialized_ = true;

        state = std::move(fresh);

        if (error) {
            error->clear();
        }

        return true;

    } catch (const std::exception& ex) {
        set_error(error, ex.what());
        return false;
    }
}

bool ModelRunner::forward_cached(
    const std::vector<int>& new_tokens,
    ModelRunnerState& state,
    std::vector<float>& logits,
    std::string* error
) const {
    if (!ready_) {
        set_error(error, "ModelRunner is not initialized");
        return false;
    }

    if (!state.initialized_ ||
        !same_config(state.config_, config_) ||
        state.caches_.size() != config_.num_layers) {
        set_error(error, "Invalid or incompatible ModelRunnerState");
        return false;
    }

    if (new_tokens.empty()) {
        set_error(error, "Input tokens cannot be empty");
        return false;
    }

    if (state.processed_tokens_ > config_.context_length ||
        new_tokens.size() >
            config_.context_length - state.processed_tokens_) {
        set_error(error, "KV cache context capacity exceeded");
        return false;
    }

    for (int token : new_tokens) {
        if (token < 0 ||
            static_cast<uint32_t>(token) >= config_.vocab_size) {
            set_error(error, "Token ID outside model vocabulary");
            return false;
        }
    }

    try {
        const size_t position_offset = state.processed_tokens_;

        std::vector<size_t> token_ids;
        token_ids.reserve(new_tokens.size());

        for (int token : new_tokens) {
            token_ids.push_back(static_cast<size_t>(token));
        }

        Tensor hidden = model_embedding(token_ids, tensors_, quantized_tensors_);

        for (size_t layer = 0; layer < config_.num_layers; ++layer) {
            hidden = run_decoder_layer(
                hidden,
                tensors_,
                quantized_tensors_,
                layer,
                config_,
                &state.caches_[layer],
                position_offset,
                &state.attention_scores_,
                &state.attention_probabilities_
            );
        }

        if (!calculate_logits(
                hidden, config_, tensors_, quantized_tensors_, logits, error)) {
            state.reset();
            return false;
        }

        state.processed_tokens_ += new_tokens.size();

        if (error) {
            error->clear();
        }

        return true;

    } catch (const std::exception& ex) {
        state.reset();
        set_error(error, ex.what());
        return false;
    }
}

bool ModelRunner::ready() const {
    return ready_;
}

const ModelConfig& ModelRunner::config() const {
    return config_;
}

bool ModelRunner::configure_architecture(
    double rope_theta,
    float rms_norm_epsilon,
    uint32_t rope_layout,
    std::string* error
) {
    if (!ready_) {
        set_error(error, "ModelRunner is not initialized");
        return false;
    }

    ModelConfig candidate = config_;
    candidate.rope_theta = rope_theta;
    candidate.rms_norm_epsilon = rms_norm_epsilon;
    candidate.rope_layout = rope_layout;

    if (!ModelLoader::validate_config(candidate, error)) {
        return false;
    }

    config_ = candidate;

    if (error) error->clear();
    return true;
}

std::string ModelRunner::model_type() const {
    bool has_int8 = false;
    bool has_int4 = false;

    for (const auto& item : quantized_tensors_) {
        if (item.second.bits == 8) has_int8 = true;
        if (item.second.bits == 4) has_int4 = true;
    }

    if (has_int8 && has_int4) return "Mixed";
    if (has_int8) return "INT8";
    if (has_int4) return "INT4";
    return "Float";
}

} // namespace nm

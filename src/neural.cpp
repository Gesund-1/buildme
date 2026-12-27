
#include "neural.h"

#include <cmath>
#include <stdexcept>
#include <limits>
#include <algorithm>

namespace nm {

Tensor rms_norm(
    const Tensor& input,
    const Tensor& weight,
    float epsilon
) {
    if (input.ndim() == 0 ||
        weight.ndim() != 1 ||
        input.shape().back() != weight.numel()) {
        throw std::invalid_argument("RMSNorm shape mismatch");
    }

    if (!(epsilon > 0.0f) || !std::isfinite(epsilon)) {
        throw std::invalid_argument("Invalid RMSNorm epsilon");
    }

    Tensor output(input.shape());

    size_t width = weight.numel();
    size_t rows = input.numel() / width;

    for (size_t r = 0; r < rows; ++r) {
        double sum = 0.0;
        size_t offset = r * width;

        for (size_t i = 0; i < width; ++i) {
            double x = input.at(offset + i);
            sum += x * x;
        }

        double mean_square = sum / width;
        double inverse = 1.0 / std::sqrt(
            mean_square + epsilon
        );

        for (size_t i = 0; i < width; ++i) {
            output.at(offset + i) =
                static_cast<float>(
                    input.at(offset + i) *
                    inverse *
                    weight.at(i)
                );
        }
    }

    return output;
}

Tensor embedding(
    const Tensor& table,
    const std::vector<size_t>& token_ids
) {
    if (table.ndim() != 2) {
        throw std::invalid_argument(
            "Embedding table must be 2D"
        );
    }

    size_t vocabulary = table.shape()[0];
    size_t dimension = table.shape()[1];

    if (token_ids.empty()) {
        throw std::invalid_argument(
            "Token list cannot be empty"
        );
    }

    Tensor output({token_ids.size(), dimension});

    for (size_t i = 0; i < token_ids.size(); ++i) {
        if (token_ids[i] >= vocabulary) {
            throw std::out_of_range(
                "Token ID outside vocabulary"
            );
        }

        for (size_t j = 0; j < dimension; ++j) {
            output.at2d(i, j) =
                table.at2d(token_ids[i], j);
        }
    }

    return output;
}

void apply_rope(
    Tensor& query,
    Tensor& key,
    size_t position_offset,
    float theta
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        query.shape() != key.shape()) {
        throw std::invalid_argument(
            "RoPE requires matching 2D tensors"
        );
    }

    size_t sequence = query.shape()[0];
    size_t dimension = query.shape()[1];

    if (dimension % 2 != 0) {
        throw std::invalid_argument(
            "RoPE dimension must be even"
        );
    }

    if (!(theta > 0.0f) || !std::isfinite(theta)) {
        throw std::invalid_argument("Invalid RoPE theta");
    }

    if (position_offset >
        std::numeric_limits<size_t>::max() - sequence) {
        throw std::overflow_error("RoPE position overflow");
    }

    for (size_t pos = 0; pos < sequence; ++pos) {
        double position =
            static_cast<double>(position_offset + pos);

        for (size_t i = 0; i < dimension; i += 2) {
            double exponent =
                static_cast<double>(i) / dimension;

            double frequency =
                1.0 / std::pow(theta, exponent);

            double angle = position * frequency;

            float cosine = static_cast<float>(
                std::cos(angle)
            );

            float sine = static_cast<float>(
                std::sin(angle)
            );

            float q0 = query.at2d(pos, i);
            float q1 = query.at2d(pos, i + 1);

            float k0 = key.at2d(pos, i);
            float k1 = key.at2d(pos, i + 1);

            query.at2d(pos, i) =
                q0 * cosine - q1 * sine;

            query.at2d(pos, i + 1) =
                q0 * sine + q1 * cosine;

            key.at2d(pos, i) =
                k0 * cosine - k1 * sine;

            key.at2d(pos, i + 1) =
                k0 * sine + k1 * cosine;
        }
    }
}

Tensor causal_mask(size_t sequence_length) {
    if (sequence_length == 0) {
        throw std::invalid_argument(
            "Sequence length cannot be zero"
        );
    }

    const float blocked =
        -std::numeric_limits<float>::infinity();

    Tensor mask(
        {sequence_length, sequence_length},
        blocked
    );

    for (size_t i = 0; i < sequence_length; ++i) {
        for (size_t j = 0; j <= i; ++j) {
            mask.at2d(i, j) = 0.0f;
        }
    }

    return mask;
}

Tensor scaled_attention(
    const Tensor& query,
    const Tensor& key,
    const Tensor& value
) {
    if (query.ndim() != 2 ||
        key.ndim() != 2 ||
        value.ndim() != 2) {
        throw std::invalid_argument(
            "Attention requires 2D tensors"
        );
    }

    size_t sequence = query.shape()[0];
    size_t dimension = query.shape()[1];

    if (sequence == 0 || dimension == 0 ||
        key.shape() != query.shape() ||
        value.shape() != query.shape()) {
        throw std::invalid_argument(
            "Attention shape mismatch"
        );
    }

    Tensor scores({sequence, sequence}, -1e9f);

    float scale = 1.0f / std::sqrt(
        static_cast<float>(dimension)
    );

    for (size_t i = 0; i < sequence; ++i) {
        for (size_t j = 0; j <= i; ++j) {
            double sum = 0.0;

            for (size_t d = 0; d < dimension; ++d) {
                sum +=
                    static_cast<double>(query.at2d(i, d)) *
                    key.at2d(j, d);
            }

            scores.at2d(i, j) =
                static_cast<float>(sum) * scale;
        }
    }

    Tensor probabilities = softmax(scores);

    Tensor output({sequence, dimension}, 0.0f);

    for (size_t i = 0; i < sequence; ++i) {
        for (size_t j = 0; j <= i; ++j) {
            float probability =
                probabilities.at2d(i, j);

            for (size_t d = 0; d < dimension; ++d) {
                output.at2d(i, d) +=
                    probability * value.at2d(j, d);
            }
        }
    }

    return output;
}

Tensor silu(const Tensor& input) {
    Tensor output(input.shape());

    for (size_t i = 0; i < input.numel(); ++i) {
        float x = input.at(i);

        float activation =
            1.0f / (1.0f + std::exp(-x));

        output.at(i) = x * activation;
    }

    return output;
}

Tensor swiglu(
    const Tensor& input,
    const Tensor& gate_weight,
    const Tensor& up_weight,
    const Tensor& down_weight
) {
    if (input.ndim() != 2 ||
        gate_weight.ndim() != 2 ||
        up_weight.ndim() != 2 ||
        down_weight.ndim() != 2) {
        throw std::invalid_argument(
            "SwiGLU requires 2D tensors"
        );
    }

    size_t input_dim = input.shape()[1];

    if (gate_weight.shape()[0] != input_dim ||
        up_weight.shape()[0] != input_dim ||
        gate_weight.shape() != up_weight.shape()) {
        throw std::invalid_argument(
            "SwiGLU projection shape mismatch"
        );
    }

    size_t hidden_dim = gate_weight.shape()[1];

    if (down_weight.shape()[0] != hidden_dim ||
        down_weight.shape()[1] != input_dim) {
        throw std::invalid_argument(
            "SwiGLU down projection mismatch"
        );
    }

    Tensor gate = matmul(input, gate_weight);
    Tensor up = matmul(input, up_weight);

    gate = silu(gate);

    Tensor activated = multiply(gate, up);

    return matmul(activated, down_weight);
}

} // namespace nm

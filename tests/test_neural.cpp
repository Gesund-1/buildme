
#include "neural.h"

#include <iostream>
#include <cmath>
#include <stdexcept>
#include <limits>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void near(float a, float b, const char* message) {
    check(std::fabs(a - b) < 0.001f, message);
}

int main() {
    try {
        // 1. RMSNorm
        nm::Tensor input({1, 2}, {3, 4});
        nm::Tensor weight({2}, {1, 1});

        nm::Tensor normalized =
            nm::rms_norm(input, weight);

        near(normalized.at2d(0, 0), 0.848528f,
             "RMSNorm first value failed");

        near(normalized.at2d(0, 1), 1.131371f,
             "RMSNorm second value failed");

        // 2. Embedding
        nm::Tensor table(
            {3, 2},
            {1, 2, 3, 4, 5, 6}
        );

        nm::Tensor embedded =
            nm::embedding(table, {0, 2});

        near(embedded.at2d(1, 0), 5,
             "Embedding failed");

        near(embedded.at2d(1, 1), 6,
             "Embedding failed");

        // 3. RoPE
        nm::Tensor q({1, 2}, {1, 0});
        nm::Tensor k({1, 2}, {0, 1});

        nm::apply_rope(q, k, 0);

        near(q.at2d(0, 0), 1,
             "RoPE position zero failed");

        near(q.at2d(0, 1), 0,
             "RoPE position zero failed");

        nm::Tensor q2({1, 2}, {1, 0});
        nm::Tensor k2({1, 2}, {0, 1});

        nm::apply_rope(q2, k2, 1);

        float original_norm = 1.0f;
        float rotated_norm =
            q2.at2d(0, 0) * q2.at2d(0, 0) +
            q2.at2d(0, 1) * q2.at2d(0, 1);

        near(rotated_norm, original_norm,
             "RoPE norm preservation failed");

        // 4. Causal mask
        nm::Tensor mask = nm::causal_mask(3);

        near(mask.at2d(2, 0), 0,
             "Causal mask allowed position failed");

        check(
            std::isinf(mask.at2d(0, 1)) &&
            mask.at2d(0, 1) < 0,
            "Causal mask blocked position failed"
        );

        // 5. Scaled attention
        nm::Tensor aq({3, 2}, 0.0f);
        nm::Tensor ak({3, 2}, 0.0f);

        nm::Tensor av(
            {3, 2},
            {1, 0, 0, 1, 1, 1}
        );

        nm::Tensor attention =
            nm::scaled_attention(aq, ak, av);

        near(attention.at2d(0, 0), 1,
             "Attention row 0 failed");

        near(attention.at2d(1, 0), 0.5f,
             "Attention row 1 failed");

        near(attention.at2d(1, 1), 0.5f,
             "Attention row 1 failed");

        near(attention.at2d(2, 0), 2.0f / 3.0f,
             "Attention row 2 failed");

        // 6. SiLU
        nm::Tensor activation =
            nm::silu(nm::Tensor({2}, {0, 1}));

        near(activation.at(0), 0,
             "SiLU zero failed");

        check(
            activation.at(1) > 0.73f &&
            activation.at(1) < 0.74f,
            "SiLU one failed"
        );

        // 7. SwiGLU
        nm::Tensor x({1, 2}, {1, 2});

        nm::Tensor gate_w(
            {2, 2},
            {1, 0, 0, 1}
        );

        nm::Tensor up_w(
            {2, 2},
            {1, 0, 0, 1}
        );

        nm::Tensor down_w(
            {2, 2},
            {1, 0, 0, 1}
        );

        nm::Tensor ff = nm::swiglu(
            x, gate_w, up_w, down_w
        );

        check(
            ff.shape() == std::vector<size_t>({1, 2}),
            "SwiGLU output shape failed"
        );

        check(
            std::isfinite(ff.at(0)) &&
            std::isfinite(ff.at(1)),
            "SwiGLU output invalid"
        );

        std::cout
            << "All neural network tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "TEST FAILED: "
                  << error.what() << '\n';

        return 1;
    }
}

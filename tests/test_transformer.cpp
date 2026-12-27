#include "transformer.h"

#include <iostream>
#include <cmath>
#include <stdexcept>
#include <string>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

bool near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) < eps;
}

bool finite_tensor(const Tensor& tensor) {
    for (size_t i = 0; i < tensor.numel(); ++i) {
        if (!std::isfinite(tensor.at(i))) {
            return false;
        }
    }
    return true;
}

void test_mha() {
    Tensor q({2, 4}, 0.0f);
    Tensor k({2, 4}, 0.0f);
    Tensor v({2, 4}, {
        1, 2, 3, 4,
        5, 6, 7, 8
    });

    Tensor output = multi_head_attention(q, k, v, 2);

    check(
        output.shape() == std::vector<size_t>({2, 4}),
        "MHA output shape"
    );

    check(
        near(output.at2d(0, 0), 1.0f) &&
        near(output.at2d(0, 1), 2.0f) &&
        near(output.at2d(0, 2), 3.0f) &&
        near(output.at2d(0, 3), 4.0f),
        "MHA causal first token"
    );

    check(
        near(output.at2d(1, 0), 3.0f) &&
        near(output.at2d(1, 1), 4.0f) &&
        near(output.at2d(1, 2), 5.0f) &&
        near(output.at2d(1, 3), 6.0f),
        "MHA causal second token"
    );

    check(finite_tensor(output), "MHA finite output");

    bool threw = false;

    try {
        multi_head_attention(q, k, v, 0);
    } catch (const std::invalid_argument&) {
        threw = true;
    }

    check(threw, "MHA rejects zero heads");
}

void test_gqa() {
    Tensor q({2, 4}, 0.0f);

    Tensor k({2, 2}, 0.0f);

    Tensor v({2, 2}, {
        2, 4,
        6, 8
    });

    Tensor output = grouped_query_attention(q, k, v, 2);

    check(
        output.shape() == std::vector<size_t>({2, 4}),
        "GQA output shape"
    );

    check(
        near(output.at2d(0, 0), 2.0f) &&
        near(output.at2d(0, 1), 4.0f) &&
        near(output.at2d(0, 2), 2.0f) &&
        near(output.at2d(0, 3), 4.0f),
        "GQA first token mapping"
    );

    check(
        near(output.at2d(1, 0), 4.0f) &&
        near(output.at2d(1, 1), 6.0f) &&
        near(output.at2d(1, 2), 4.0f) &&
        near(output.at2d(1, 3), 6.0f),
        "GQA shared KV head"
    );

    check(finite_tensor(output), "GQA finite output");

    bool threw = false;

    try {
        grouped_query_attention(q, k, v, 0);
    } catch (const std::invalid_argument&) {
        threw = true;
    }

    check(threw, "GQA rejects zero heads");
}

void test_kv_cache() {
    KVCache cache(3, 1, 2);

    Tensor key1({2, 2}, {
        1, 2,
        3, 4
    });

    Tensor value1({2, 2}, {
        5, 6,
        7, 8
    });

    cache.append(key1, value1);

    check(cache.size() == 2, "KV Cache append");

    check(
        near(cache.keys().at2d(1, 1), 4.0f) &&
        near(cache.values().at2d(1, 0), 7.0f),
        "KV Cache stored values"
    );

    Tensor key2({1, 2}, {9, 10});
    Tensor value2({1, 2}, {11, 12});

    cache.append(key2, value2);

    check(cache.size() == 3, "KV Cache capacity");

    bool overflow = false;

    try {
        cache.append(key2, value2);
    } catch (const std::runtime_error&) {
        overflow = true;
    }

    check(overflow, "KV Cache rejects overflow");

    cache.clear();

    check(cache.size() == 0, "KV Cache clear");

    cache.append(key2, value2);

    check(
        cache.size() == 1 &&
        near(cache.keys().at2d(0, 0), 9.0f),
        "KV Cache reuse after clear"
    );
}

void test_attention_with_cache() {
    KVCache cache(4, 1, 2);

    Tensor q1({1, 4}, 0.0f);
    Tensor k1({1, 2}, {1, 2});
    Tensor v1({1, 2}, {3, 5});

    Tensor out1 = attention_with_cache(
        q1, k1, v1, cache, 2
    );

    check(
        out1.shape() == std::vector<size_t>({1, 4}),
        "Cached attention output shape"
    );

    check(
        near(out1.at2d(0, 0), 3.0f) &&
        near(out1.at2d(0, 1), 5.0f) &&
        near(out1.at2d(0, 2), 3.0f) &&
        near(out1.at2d(0, 3), 5.0f),
        "Cached attention first token"
    );

    Tensor q2({1, 4}, 0.0f);
    Tensor k2({1, 2}, {2, 3});
    Tensor v2({1, 2}, {7, 9});

    Tensor out2 = attention_with_cache(
        q2, k2, v2, cache, 2
    );

    check(cache.size() == 2, "Cached attention grows cache");

    check(
        near(out2.at2d(0, 0), 5.0f) &&
        near(out2.at2d(0, 1), 7.0f) &&
        near(out2.at2d(0, 2), 5.0f) &&
        near(out2.at2d(0, 3), 7.0f),
        "Cached attention uses previous token"
    );

    check(finite_tensor(out2), "Cached attention finite output");
}

void test_decoder_block() {
    const size_t hidden = 4;

    Tensor input({2, hidden}, {
        1, 2, 3, 4,
        5, 6, 7, 8
    });

    TransformerWeights weights = {
        Tensor({hidden}, 0.0f),
        Tensor({hidden}, 0.0f),

        Tensor({hidden, hidden}, 0.0f),
        Tensor({hidden, hidden}, 0.0f),
        Tensor({hidden, hidden}, 0.0f),
        Tensor({hidden, hidden}, 0.0f),

        Tensor({hidden, hidden}, 0.0f),
        Tensor({hidden, hidden}, 0.0f),
        Tensor({hidden, hidden}, 0.0f)
    };

    Tensor output = transformer_decoder_block(
        input,
        weights,
        2
    );

    check(
        output.shape() == input.shape(),
        "Decoder output shape"
    );

    check(
        near(output.at2d(0, 0), 1.0f) &&
        near(output.at2d(0, 3), 4.0f) &&
        near(output.at2d(1, 0), 5.0f) &&
        near(output.at2d(1, 3), 8.0f),
        "Decoder residual connection"
    );

    check(
        finite_tensor(output),
        "Decoder finite output"
    );
}

int main() {
    std::cout << "NanoMind Transformer Tests\n";
    std::cout << "===========================\n";

    test_mha();
    test_gqa();
    test_kv_cache();
    test_attention_with_cache();
    test_decoder_block();

    std::cout << "\n===========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

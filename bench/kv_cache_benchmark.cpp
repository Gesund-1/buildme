#include "model_runner.h"
#include "cpu_backend.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;
using Clock = std::chrono::steady_clock;

static void add_weight(
    std::vector<ModelTensor>& tensors,
    const std::string& name,
    const std::vector<size_t>& shape,
    float value
) {
    tensors.emplace_back(name, Tensor(shape, value));
}

static std::vector<ModelTensor> make_model(const ModelConfig& c) {
    std::vector<ModelTensor> tensors;

    add_weight(tensors, "tok_embeddings.weight",
               {c.vocab_size, c.hidden_size}, 0.01f);
    add_weight(tensors, "norm.weight",
               {c.hidden_size}, 1.0f);
    add_weight(tensors, "output.weight",
               {c.vocab_size, c.hidden_size}, 0.01f);

    const size_t head_dim = c.hidden_size / c.num_heads;
    const size_t kv_dim = c.num_kv_heads * head_dim;

    for (uint32_t layer = 0; layer < c.num_layers; ++layer) {
        const std::string p =
            "layers." + std::to_string(layer) + ".";

        add_weight(tensors, p + "attention_norm.weight",
                   {c.hidden_size}, 1.0f);
        add_weight(tensors, p + "attention.wq.weight",
                   {c.hidden_size, c.hidden_size}, 0.01f);
        add_weight(tensors, p + "attention.wk.weight",
                   {kv_dim, c.hidden_size}, 0.01f);
        add_weight(tensors, p + "attention.wv.weight",
                   {kv_dim, c.hidden_size}, 0.01f);
        add_weight(tensors, p + "attention.wo.weight",
                   {c.hidden_size, c.hidden_size}, 0.01f);
        add_weight(tensors, p + "ffn_norm.weight",
                   {c.hidden_size}, 1.0f);
        add_weight(tensors, p + "feed_forward.w1.weight",
                   {c.hidden_size, c.intermediate_size}, 0.01f);
        add_weight(tensors, p + "feed_forward.w3.weight",
                   {c.hidden_size, c.intermediate_size}, 0.01f);
        add_weight(tensors, p + "feed_forward.w2.weight",
                   {c.intermediate_size, c.hidden_size}, 0.01f);
    }

    return tensors;
}

static double elapsed_ms(
    Clock::time_point start,
    Clock::time_point finish
) {
    return std::chrono::duration<double, std::milli>(
        finish - start
    ).count();
}

static bool same_logits(
    const std::vector<float>& a,
    const std::vector<float>& b
) {
    if (a.size() != b.size()) return false;

    for (size_t i = 0; i < a.size(); ++i) {
        if (!std::isfinite(a[i]) ||
            !std::isfinite(b[i]) ||
            std::fabs(a[i] - b[i]) > 1e-4f) {
            return false;
        }
    }

    return true;
}

int main() {
    const ModelConfig config{
        256, 64, 2, 4, 2, 128, 128
    };

    const size_t prompt_size = 32;
    const size_t generated_tokens = 16;
    const int repetitions = 3;

    ModelRunner model;
    std::string error;

    std::cout << "GeMind KV Cache Benchmark\n";
    std::cout << "Backend: " << cpu::backend_name() << "\n";
    std::cout << "Model: vocab=256 hidden=64 layers=2\n";
    std::cout << "Prompt: " << prompt_size
              << " tokens, decode: " << generated_tokens
              << " tokens\n";

    if (!model.initialize(config, make_model(config), &error)) {
        std::cerr << "Model initialization failed: "
                  << error << '\n';
        return 1;
    }

    double full_prefill_total = 0.0;
    double full_decode_total = 0.0;
    double cached_prefill_total = 0.0;
    double cached_decode_total = 0.0;

    std::vector<float> full_logits;
    std::vector<float> cached_logits;

    for (int run = 0; run < repetitions; ++run) {
        std::vector<int> prompt;
        for (size_t i = 0; i < prompt_size; ++i) {
            prompt.push_back(static_cast<int>(i % config.vocab_size));
        }

        std::vector<int> full_context = prompt;

        auto start = Clock::now();
        if (!model.forward(full_context, full_logits, &error)) {
            std::cerr << "Full prefill failed: " << error << '\n';
            return 1;
        }
        auto finish = Clock::now();
        full_prefill_total += elapsed_ms(start, finish);

        start = Clock::now();
        for (size_t i = 0; i < generated_tokens; ++i) {
            full_context.push_back(
                static_cast<int>((i + 71) % config.vocab_size)
            );

            if (!model.forward(full_context, full_logits, &error)) {
                std::cerr << "Full decode failed: " << error << '\n';
                return 1;
            }
        }
        finish = Clock::now();
        full_decode_total += elapsed_ms(start, finish);

        ModelRunnerState state;
        if (!model.create_state(state, &error)) {
            std::cerr << "Cache initialization failed: "
                      << error << '\n';
            return 1;
        }

        start = Clock::now();
        if (!model.forward_cached(prompt, state, cached_logits, &error)) {
            std::cerr << "Cached prefill failed: " << error << '\n';
            return 1;
        }
        finish = Clock::now();
        cached_prefill_total += elapsed_ms(start, finish);

        start = Clock::now();
        for (size_t i = 0; i < generated_tokens; ++i) {
            const int token =
                static_cast<int>((i + 71) % config.vocab_size);

            if (!model.forward_cached({token}, state,
                                      cached_logits, &error)) {
                std::cerr << "Cached decode failed: "
                          << error << '\n';
                return 1;
            }
        }
        finish = Clock::now();
        cached_decode_total += elapsed_ms(start, finish);

        if (!same_logits(full_logits, cached_logits)) {
            std::cerr << "ERROR: Full and cached logits differ.\n";
            return 1;
        }
    }

    const double full_prefill = full_prefill_total / repetitions;
    const double full_decode = full_decode_total / repetitions;
    const double cached_prefill = cached_prefill_total / repetitions;
    const double cached_decode = cached_decode_total / repetitions;

    std::cout << "\nAverage time (" << repetitions << " runs)\n";
    std::cout << "Full-context prefill: " << full_prefill << " ms\n";
    std::cout << "KV-cache prefill:     " << cached_prefill << " ms\n";
    std::cout << "Full-context decode:  " << full_decode << " ms\n";
    std::cout << "KV-cache decode:      " << cached_decode << " ms\n";

    std::cout << "\nDecode throughput\n";
    std::cout << "Full-context: "
              << generated_tokens * 1000.0 / full_decode
              << " tokens/sec\n";
    std::cout << "KV cache:     "
              << generated_tokens * 1000.0 / cached_decode
              << " tokens/sec\n";

    std::cout << "\nLogits equivalence: PASS\n";
    std::cout << "KV cache position: "
              << prompt_size + generated_tokens << '\n';

    return 0;
}

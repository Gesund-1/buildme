#include "cached_chat_runtime.h"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++failed;
        std::cout << "[FAIL] " << name << "\n";
    }
}

Tokenizer make_tokenizer() {
    Tokenizer tokenizer;

    tokenizer.add_special_token("<bos>");
    tokenizer.add_special_token("<eos>");

    tokenizer.set_bos_token("<bos>");
    tokenizer.set_eos_token("<eos>");

    tokenizer.add_token("hello");
    tokenizer.add_token(" world");
    tokenizer.add_token("test");
    tokenizer.add_token(" answer");

    return tokenizer;
}

void add_weight(
    std::vector<ModelTensor>& tensors,
    const std::string& name,
    const std::vector<size_t>& shape,
    float value = 0.0f
) {
    tensors.emplace_back(
        name,
        Tensor(shape, value)
    );
}

bool make_model(ModelRunner& model, size_t vocab_size) {
    ModelConfig config;

    config.vocab_size = static_cast<uint32_t>(vocab_size);
    config.hidden_size = 4;
    config.num_layers = 1;
    config.num_heads = 2;
    config.num_kv_heads = 1;
    config.intermediate_size = 8;
    config.context_length = 32;

    std::vector<ModelTensor> tensors;

    add_weight(
        tensors,
        "tok_embeddings.weight",
        {vocab_size, 4},
        0.1f
    );

    add_weight(tensors, "norm.weight", {4}, 1.0f);

    // Buat EOS (token ID 1) menjadi prediksi tertinggi
    // khusus untuk pengujian penghentian generation.
    std::vector<float> output_values(vocab_size * 4, 0.0f);

    if (vocab_size > 1) {
        for (size_t i = 0; i < 4; ++i) {
            output_values[4 + i] = 1.0f;
        }
    }

    tensors.emplace_back(
        "output.weight",
        Tensor({vocab_size, 4}, output_values)
    );

    add_weight(
        tensors,
        "layers.0.attention_norm.weight",
        {4},
        1.0f
    );

    add_weight(
        tensors,
        "layers.0.attention.wq.weight",
        {4, 4},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.attention.wk.weight",
        {2, 4},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.attention.wv.weight",
        {2, 4},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.attention.wo.weight",
        {4, 4},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.ffn_norm.weight",
        {4},
        1.0f
    );

    add_weight(
        tensors,
        "layers.0.feed_forward.w1.weight",
        {4, 8},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.feed_forward.w3.weight",
        {4, 8},
        0.01f
    );

    add_weight(
        tensors,
        "layers.0.feed_forward.w2.weight",
        {8, 4},
        0.01f
    );

    std::string error;

    if (!model.initialize(config, tensors, &error)) {
        std::cout << "Model initialization error: "
                  << error << "\n";
        return false;
    }

    return true;
}

int main() {
    std::cout << "NanoMind Cached Chat Runtime Tests\n";
    std::cout << "===================================\n";

    Tokenizer tokenizer = make_tokenizer();

    ModelRunner model;
    const bool model_ok = make_model(
        model,
        tokenizer.vocab_size()
    );

    check(model_ok, "Synthetic model initializes");

    if (!model_ok) {
        return 1;
    }

    // 1. Runtime siap.
    CachedChatRuntime runtime(tokenizer, model);

    check(
        runtime.ready(),
        "Cached runtime is ready"
    );

    check(
        runtime.processed_tokens() == 0,
        "Initial cache position is zero"
    );

    // 2. Prefill dan generation.
    CachedChatOptions options;
    options.generation.do_sample = false;
    options.generation.max_new_tokens = 2;

    const CachedChatResult first = runtime.reply(
        "hello",
        options
    );

    check(
        first.success(),
        "First cached reply succeeds"
    );

    check(
        first.prompt_tokens.size() == 2,
        "First prompt contains BOS and user token"
    );

    check(
        first.generated_count == 2,
        "First reply generates two tokens"
    );

    check(
        runtime.processed_tokens() == 4,
        "Prompt and generated tokens are cached"
    );

    check(
        runtime.history().size() == 4,
        "History contains first prompt and response"
    );

    check(
        first.total_cached_tokens == 4,
        "Result reports cache position"
    );

    // 3. Pesan kedua memakai cache yang sama.
    const size_t before_second = runtime.processed_tokens();

    const CachedChatResult second = runtime.reply(
        "test",
        options
    );

    check(
        second.success(),
        "Second conversation turn succeeds"
    );

    check(
        second.prompt_tokens.size() == 2,
        "Second prompt is encoded"
    );

    check(
        runtime.processed_tokens() ==
            before_second + second.prompt_tokens.size() +
            second.generated_count,
        "Second turn appends only new tokens"
    );

    check(
        runtime.history().size() ==
            runtime.processed_tokens(),
        "History and cache positions remain synchronized"
    );

    // 4. Reset sesi.
    runtime.reset();

    check(
        runtime.processed_tokens() == 0,
        "Reset clears KV cache position"
    );

    check(
        runtime.history().empty(),
        "Reset clears token history"
    );

    check(
        runtime.ready(),
        "Runtime remains ready after reset"
    );

    // 5. Runtime dapat dipakai lagi setelah reset.
    const CachedChatResult after_reset = runtime.reply(
        "hello",
        options
    );

    check(
        after_reset.success(),
        "Reply succeeds after reset"
    );

    check(
        runtime.processed_tokens() == 4,
        "Cache position restarts after reset"
    );

    // 6. Input kosong.
    const CachedChatResult empty = runtime.reply(
        "",
        options
    );

    check(
        !empty.success(),
        "Empty user input is rejected"
    );

    // 7. Opsi generation tidak valid.
    CachedChatOptions invalid_options;
    invalid_options.generation.top_p = 0.0f;

    const size_t before_invalid = runtime.processed_tokens();

    const CachedChatResult invalid = runtime.reply(
        "test",
        invalid_options
    );

    check(
        !invalid.success(),
        "Invalid generation options are rejected"
    );

    check(
        runtime.processed_tokens() == before_invalid,
        "Invalid options do not change cache"
    );

    // 8. EOS.
    CachedChatOptions eos_options;
    eos_options.generation.do_sample = false;
    eos_options.generation.max_new_tokens = 5;
    eos_options.generation.eos_token_id = tokenizer.eos_id();

    runtime.reset();

    const CachedChatResult eos_result = runtime.reply(
        "hello",
        eos_options
    );

    check(
        eos_result.success(),
        "EOS reply succeeds"
    );

    check(
        eos_result.stopped_by_eos,
        "EOS stops generation"
    );

    check(
        eos_result.generated_count == 0,
        "EOS is not added to generated text"
    );

    check(
        runtime.processed_tokens() == 2,
        "EOS is not appended to KV cache"
    );

    // 9. EOS ID di luar vocabulary.
    CachedChatOptions bad_eos_options;
    bad_eos_options.generation.eos_token_id = 999;

    const size_t before_bad_eos = runtime.processed_tokens();

    const CachedChatResult bad_eos = runtime.reply(
        "test",
        bad_eos_options
    );

    check(
        !bad_eos.success(),
        "EOS outside vocabulary is rejected"
    );

    check(
        runtime.processed_tokens() == before_bad_eos,
        "Invalid EOS does not change cache"
    );

    // 10. Kegagalan akibat kapasitas KV cache.
    runtime.reset();

    CachedChatOptions overflow_options;
    overflow_options.generation.do_sample = false;
    overflow_options.generation.max_new_tokens = 40;

    const CachedChatResult overflow_result = runtime.reply(
        "hello",
        overflow_options
    );

    check(
        !overflow_result.success(),
        "Generation fails when KV cache capacity is exceeded"
    );

    check(
        runtime.processed_tokens() == 32,
        "Valid KV cache is preserved after capacity error"
    );

    check(
        runtime.history().size() == 32,
        "History remains synchronized after capacity error"
    );

    std::cout << "\nPassed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

#include "chat_session_manager.h"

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
    tensors.emplace_back(name, Tensor(shape, value));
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
    std::cout << "NanoMind Chat Session Manager Tests\n";
    std::cout << "====================================\n";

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

    ChatSessionManager manager(tokenizer, model);

    check(
        manager.ready(),
        "Session manager is ready"
    );

    check(
        manager.session_count() == 0,
        "Initial session count is zero"
    );

    const std::string session_a = manager.create_session();
    const std::string session_b = manager.create_session();

    check(
        !session_a.empty() && !session_b.empty(),
        "Two sessions are created"
    );

    check(
        session_a != session_b,
        "Session IDs are unique"
    );

    check(
        manager.session_count() == 2,
        "Session count becomes two"
    );

    check(
        manager.has_session(session_a) &&
        manager.has_session(session_b),
        "Both sessions can be found"
    );

    CachedChatOptions options;
    options.generation.do_sample = false;
    options.generation.max_new_tokens = 2;

    const CachedChatResult reply_a = manager.reply(
        session_a,
        "hello",
        options
    );

    const CachedChatResult reply_b = manager.reply(
        session_b,
        "test",
        options
    );

    check(
        reply_a.success() && reply_b.success(),
        "Both sessions generate replies"
    );

    check(
        manager.processed_tokens(session_a) == 4 &&
        manager.processed_tokens(session_b) == 4,
        "Each session has its own cache position"
    );

    const std::vector<int>* history_a =
        manager.history(session_a);

    const std::vector<int>* history_b =
        manager.history(session_b);

    check(
        history_a != nullptr &&
        history_b != nullptr &&
        !history_a->empty() &&
        !history_b->empty() &&
        history_a->at(1) != history_b->at(1),
        "Session histories are independent"
    );

    check(
        manager.reset_session(session_a),
        "First session resets"
    );

    check(
        manager.processed_tokens(session_a) == 0 &&
        manager.history(session_a)->empty(),
        "Reset clears only first session"
    );

    check(
        manager.processed_tokens(session_b) == 4 &&
        manager.history(session_b)->size() == 4,
        "Second session remains unchanged after reset"
    );

    check(
        manager.remove_session(session_a),
        "First session is removed"
    );

    check(
        !manager.has_session(session_a) &&
        manager.has_session(session_b),
        "Removing one session preserves the other"
    );

    check(
        manager.session_count() == 1,
        "Session count decreases after removal"
    );

    check(
        manager.history(session_a) == nullptr,
        "Removed session has no history"
    );

    const CachedChatResult missing = manager.reply(
        "invalid-session",
        "hello",
        options
    );

    check(
        !missing.success(),
        "Unknown session ID is rejected"
    );

    check(
        !manager.remove_session("invalid-session"),
        "Removing unknown session returns false"
    );

    check(
        !manager.reset_session("invalid-session"),
        "Resetting unknown session returns false"
    );

    check(
        manager.processed_tokens("invalid-session") == 0,
        "Unknown session has zero processed tokens"
    );

    std::cout << "\nPassed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

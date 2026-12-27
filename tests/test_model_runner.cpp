#include "model_runner.h"

#include <cmath>
#include <cstdio>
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

Tensor make_tensor(
    const std::vector<size_t>& shape,
    float value
) {
    return Tensor(shape, value);
}

void add_weight(
    std::vector<ModelTensor>& tensors,
    const std::string& name,
    const std::vector<size_t>& shape,
    float value
) {
    tensors.emplace_back(name, make_tensor(shape, value));
}

std::vector<ModelTensor> make_model() {
    std::vector<ModelTensor> tensors;

    add_weight(tensors, "tok_embeddings.weight",
               {8, 4}, 0.05f);

    add_weight(tensors, "norm.weight",
               {4}, 1.0f);

    add_weight(tensors, "output.weight",
               {8, 4}, 0.02f);

    const std::string prefix = "layers.0.";

    add_weight(tensors, prefix + "attention_norm.weight",
               {4}, 1.0f);

    add_weight(tensors, prefix + "attention.wq.weight",
               {4, 4}, 0.05f);

    add_weight(tensors, prefix + "attention.wk.weight",
               {2, 4}, 0.05f);

    add_weight(tensors, prefix + "attention.wv.weight",
               {2, 4}, 0.05f);

    add_weight(tensors, prefix + "attention.wo.weight",
               {4, 4}, 0.05f);

    add_weight(tensors, prefix + "ffn_norm.weight",
               {4}, 1.0f);

    add_weight(tensors, prefix + "feed_forward.w1.weight",
               {4, 8}, 0.03f);

    add_weight(tensors, prefix + "feed_forward.w3.weight",
               {4, 8}, 0.03f);

    add_weight(tensors, prefix + "feed_forward.w2.weight",
               {8, 4}, 0.03f);

    return tensors;
}

bool close_logits(
    const std::vector<float>& a,
    const std::vector<float>& b,
    float tolerance = 1e-4f
) {
    if (a.size() != b.size()) {
        return false;
    }

    for (size_t i = 0; i < a.size(); ++i) {
        if (!std::isfinite(a[i]) ||
            !std::isfinite(b[i]) ||
            std::fabs(a[i] - b[i]) > tolerance) {
            return false;
        }
    }

    return true;
}

int main() {
    std::cout << "NanoMind Model Runner Tests\n";
    std::cout << "===========================\n";

    ModelConfig config{
        8, 4, 1, 2, 1, 8, 8
    };

    ModelRunner runner;
    std::string error;

    check(!runner.ready(), "Runner initially not ready");

    check(
        runner.initialize(config, make_model(), &error),
        "Initialize valid model"
    );

    check(runner.ready(), "Runner becomes ready");

    std::vector<float> logits;

    check(
        runner.forward({1, 2}, logits, &error),
        "Forward pass with two tokens"
    );

    check(
        logits.size() == config.vocab_size,
        "Logits vocabulary dimension"
    );

    bool finite = logits.size() == config.vocab_size;

    for (float value : logits) {
        if (!std::isfinite(value)) {
            finite = false;
        }
    }

    check(finite, "All logits are finite");

    check(
        runner.forward({3}, logits, &error),
        "Forward pass with one token"
    );

    check(
        !runner.forward({99}, logits, &error),
        "Reject token outside vocabulary"
    );

    check(
        !runner.forward({1,2,3,4,5,6,7,1,2}, logits, &error),
        "Reject context beyond maximum length"
    );

    check(
        !runner.forward({}, logits, &error),
        "Reject empty context"
    );

    std::vector<ModelTensor> incomplete = make_model();
    incomplete.pop_back();

    ModelRunner invalid_runner;

    check(
        !invalid_runner.initialize(config, incomplete, &error),
        "Reject missing required weight"
    );

    check(
        !invalid_runner.ready(),
        "Invalid model remains unavailable"
    );

    ModelConfig bad_config{
        8, 6, 1, 2, 1, 8, 8
    };

    ModelRunner bad_runner;

    check(
        !bad_runner.initialize(bad_config, make_model(), &error),
        "Reject incompatible RoPE dimensions"
    );

    // Tied embeddings: output.weight may be omitted.
    std::vector<ModelTensor> tied_model;
    Tensor tied_embedding = make_tensor({8, 4}, 0.0f);

    for (const auto& item : make_model()) {
        if (item.name == "tok_embeddings.weight") {
            tied_embedding = item.value;
        }
        if (item.name != "output.weight") {
            tied_model.push_back(item);
        }
    }

    std::vector<ModelTensor> explicit_tied_model = tied_model;
    explicit_tied_model.emplace_back("output.weight", tied_embedding);

    ModelRunner tied_runner;
    ModelRunner explicit_tied_runner;

    check(
        tied_runner.initialize(config, tied_model, &error),
        "Initialize FP32 tied-embedding model"
    );

    check(
        explicit_tied_runner.initialize(
            config, explicit_tied_model, &error
        ),
        "Initialize FP32 explicit tied-output reference"
    );

    std::vector<float> tied_logits;
    std::vector<float> explicit_tied_logits;

    check(
        tied_runner.forward({1, 2, 3}, tied_logits, &error),
        "FP32 tied-embedding forward"
    );

    check(
        explicit_tied_runner.forward(
            {1, 2, 3}, explicit_tied_logits, &error
        ),
        "FP32 explicit tied-output forward"
    );

    check(
        close_logits(tied_logits, explicit_tied_logits),
        "FP32 tied logits match shared embedding projection"
    );

    const std::string model_path = "test_model_runner.nm";

    std::vector<ModelTensor> model_tensors = make_model();

    check(
        ModelLoader::save(
            model_path, config, model_tensors, &error
        ),
        "Save test model"
    );

    ModelRunner loaded_runner;

    check(
        loaded_runner.load(model_path, &error),
        "Load model through ModelRunner"
    );

    check(
        loaded_runner.forward({1, 2}, logits, &error),
        "Forward pass after loading model"
    );

    std::remove(model_path.c_str());

    // KV Cache tests.
    ModelRunnerState state;

    check(
        runner.create_state(state, &error),
        "Create KV cache state"
    );

    check(
        state.initialized(),
        "KV state initialized"
    );

    check(
        state.processed_tokens() == 0,
        "Initial cache position is zero"
    );

    std::vector<float> cached_logits;

    check(
        runner.forward_cached({1, 2}, state, cached_logits, &error),
        "KV cache prefill with two tokens"
    );

    check(
        state.processed_tokens() == 2,
        "Cache stores two processed tokens"
    );

    std::vector<float> full_logits;

    check(
        runner.forward({1, 2}, full_logits, &error),
        "Full-context reference after prefill"
    );

    check(
        close_logits(cached_logits, full_logits),
        "Prefill logits match full-context logits"
    );

    check(
        runner.forward_cached({3}, state, cached_logits, &error),
        "Incremental decoding with one token"
    );

    check(
        state.processed_tokens() == 3,
        "Cache position advances to three"
    );

    check(
        runner.forward({1, 2, 3}, full_logits, &error),
        "Full-context reference after incremental token"
    );

    check(
        close_logits(cached_logits, full_logits),
        "Incremental logits match full-context logits"
    );

    check(
        runner.forward_cached({4, 5}, state, cached_logits, &error),
        "Incremental decoding with two tokens"
    );

    check(
        state.processed_tokens() == 5,
        "Cache position advances to five"
    );

    check(
        runner.forward({1, 2, 3, 4, 5}, full_logits, &error),
        "Full-context reference after second increment"
    );

    check(
        close_logits(cached_logits, full_logits),
        "Multi-token incremental logits match full-context"
    );

    state.reset();

    check(
        state.processed_tokens() == 0,
        "Reset clears cache position"
    );

    check(
        runner.forward_cached({6}, state, cached_logits, &error),
        "Cached inference works after reset"
    );

    check(
        state.processed_tokens() == 1,
        "Cache position restarts after reset"
    );

    check(
        !runner.forward_cached({99}, state, cached_logits, &error),
        "Reject invalid cached token"
    );

    check(
        state.processed_tokens() == 1,
        "Invalid token does not change cache"
    );

    state.reset();

    check(
        runner.forward_cached({1,2,3,4,5,6,7,1}, state,
                               cached_logits, &error),
        "Fill cache to context capacity"
    );

    check(
        state.processed_tokens() == 8,
        "Cache reaches context capacity"
    );

    check(
        !runner.forward_cached({2}, state, cached_logits, &error),
        "Reject token beyond cache capacity"
    );

    check(
        state.processed_tokens() == 8,
        "Capacity rejection preserves cache position"
    );

    state.reset();

    std::cout << "===========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

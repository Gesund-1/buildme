#include "gemind_model_loader.h"
#include "generation.h"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static bool test_package(const std::string& path) {
    std::cout << "\n========================================\n";
    std::cout << "Testing package: " << path << "\n";
    std::cout << "========================================\n";

    ModelRunner model;
    Tokenizer tokenizer;
    std::string error;

    if (!GemindModelLoader::load(path, model, tokenizer, &error)) {
        std::cout << "[FAIL] Package loading: " << error << "\n";
        return false;
    }

    std::cout << "[PASS] Package loaded\n";
    std::cout << "[INFO] Model type: " << model.model_type() << "\n";

    const ModelConfig& config = model.config();

    if (!model.ready() || tokenizer.vocab_size() != config.vocab_size) {
        std::cout << "[FAIL] Runtime configuration mismatch\n";
        return false;
    }

    std::cout << "[PASS] Model and tokenizer ready\n";

    std::vector<int> prompt = tokenizer.encode("hello", true, false);

    if (prompt.empty() || prompt.size() >= config.context_length) {
        std::cout << "[FAIL] Invalid prompt or insufficient context\n";
        return false;
    }

    for (int token : prompt) {
        if (token < 0 ||
            static_cast<size_t>(token) >= config.vocab_size) {
            std::cout << "[FAIL] Invalid prompt token ID\n";
            return false;
        }
    }

    std::cout << "[PASS] Tokenizer prompt encoding\n";
    std::cout << "[INFO] Prompt tokens: " << prompt.size() << "\n";

    ModelRunnerState state;

    if (!model.create_state(state, &error)) {
        std::cout << "[FAIL] KV cache creation: " << error << "\n";
        return false;
    }

    std::cout << "[PASS] KV cache created\n";

    size_t processed_tokens = 0;
    size_t forward_calls = 0;

    LogitsProvider provider = [&](
        const std::vector<int>& context,
        std::vector<float>& logits
    ) {
        if (context.size() <= processed_tokens) {
            error = "No new tokens available for cached forward";
            return false;
        }

        if (context.size() > config.context_length) {
            error = "Context exceeds model capacity";
            return false;
        }

        std::vector<int> new_tokens(
            context.begin() + processed_tokens,
            context.end()
        );

        if (!model.forward_cached(
                new_tokens, state, logits, &error)) {
            return false;
        }

        processed_tokens = context.size();
        ++forward_calls;

        if (logits.size() != config.vocab_size) {
            error = "Logits vocabulary size mismatch";
            return false;
        }

        for (float value : logits) {
            if (!std::isfinite(value)) {
                error = "Non-finite logits detected";
                return false;
            }
        }

        std::cout << "[LOGITS] Token scores:" << "\\n";
        for (size_t i = 0; i < logits.size(); ++i) {
            std::cout << "  ID " << i
                      << " [" << tokenizer.token(static_cast<int>(i))
                      << "] = " << logits[i] << "\\n";
        }

        const int predicted = Generation::greedy(logits);
        std::cout << "[LOGITS] Greedy prediction: " << predicted;
        if (predicted >= 0) {
            std::cout << " [" << tokenizer.token(predicted) << "]";
        }
        std::cout << "\\n";

        return true;
    };

    GenerationOptions options;
    options.max_new_tokens =
        std::min<size_t>(3, config.context_length - prompt.size());
    options.do_sample = false;
    options.temperature = 0.0f;
    options.eos_token_id = tokenizer.eos_id();

    std::vector<int> streamed_tokens;

    TokenCallback callback = [&](
        int token,
        size_t count
    ) {
        if (token < 0 ||
            static_cast<size_t>(token) >= config.vocab_size) {
            return false;
        }

        streamed_tokens.push_back(token);
        std::cout << "[TOKEN " << count << "] " << token << "\n";
        return true;
    };

    GenerationResult result = Generation::generate_streaming(
        prompt,
        config.vocab_size,
        provider,
        callback,
        options
    );

    if (!result.success()) {
        std::cout << "[FAIL] Generation: " << result.error << "\n";
        return false;
    }

    if (result.generated_tokens == 0 ||
        result.tokens.empty()) {
        std::cout << "[FAIL] No tokens generated\n";
        return false;
    }

    if (result.tokens != streamed_tokens ||
        result.generated_tokens != result.tokens.size()) {
        std::cout << "[FAIL] Streaming result mismatch\n";
        return false;
    }

    std::cout << "[PASS] Cached forward inference\n";
    std::cout << "[PASS] Logits validation\n";
    std::cout << "[PASS] Token generation\n";
    std::cout << "[PASS] Streaming callback\n";

    std::cout << "[INFO] Forward calls: " << forward_calls << "\n";
    std::cout << "[INFO] Generated tokens: "
              << result.generated_tokens << "\n";
    std::cout << "[INFO] Decoded output: "
              << tokenizer.decode(result.tokens, true) << "\n";

    return true;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout
            << "Usage: test_gemind_generation <model.gemind> "
            << "[model-int8.gemind] [model-int4.gemind]\n";
        return 1;
    }

    int passed = 0;
    int failed = 0;

    for (int i = 1; i < argc; ++i) {
        if (test_package(argv[i])) {
            ++passed;
        } else {
            ++failed;
        }
    }

    std::cout << "\n========== RUNTIME TEST SUMMARY ==========\n";
    std::cout << "Packages passed: " << passed << "\n";
    std::cout << "Packages failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

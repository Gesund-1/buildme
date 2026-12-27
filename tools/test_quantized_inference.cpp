#include "model_runner.h"

#include <iostream>
#include <vector>
#include <string>
#include <cmath>

using namespace nm;

bool test_model(const std::string& path) {
    std::cout << "\nTesting: " << path << "\n";

    ModelRunner runner;
    std::string error;

    if (!runner.load_quantized(path, &error)) {
        std::cout << "[FAIL] Load: " << error << "\n";
        return false;
    }

    std::cout << "[PASS] Model loaded\n";

    if (!runner.ready()) {
        std::cout << "[FAIL] Model not ready\n";
        return false;
    }

    std::vector<float> logits;

    if (!runner.forward({1, 2, 3}, logits, &error)) {
        std::cout << "[FAIL] Forward: " << error << "\n";
        return false;
    }

    if (logits.size() != runner.config().vocab_size) {
        std::cout << "[FAIL] Incorrect logits size\n";
        return false;
    }

    for (float value : logits) {
        if (!std::isfinite(value)) {
            std::cout << "[FAIL] Non-finite logits\n";
            return false;
        }
    }

    std::cout << "[PASS] Forward inference\n";
    std::cout << "[PASS] Logits size: " << logits.size() << "\n";

    ModelRunnerState state;

    if (!runner.create_state(state, &error)) {
        std::cout << "[FAIL] Create state: " << error << "\n";
        return false;
    }

    std::vector<float> cached_logits;

    if (!runner.forward_cached(
            {1, 2}, state, cached_logits, &error)) {
        std::cout << "[FAIL] Cached prefill: " << error << "\n";
        return false;
    }

    if (!runner.forward_cached(
            {3}, state, cached_logits, &error)) {
        std::cout << "[FAIL] Cached decode: " << error << "\n";
        return false;
    }

    std::cout << "[PASS] KV cache prefill\n";
    std::cout << "[PASS] KV cache incremental decode\n";

    return true;
}

int main() {
    int passed = 0;
    int failed = 0;

    if (test_model("model-int8.nmqm")) ++passed;
    else ++failed;

    if (test_model("model-int4.nmqm")) ++passed;
    else ++failed;

    std::cout << "\n========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

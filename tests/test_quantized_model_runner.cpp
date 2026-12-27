#include "model_runner.h"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

static void check(bool condition, const std::string& name) {
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++failed;
        std::cout << "[FAIL] " << name << "\n";
    }
}

static Tensor patterned(const std::vector<size_t>& shape, float base) {
    size_t count = 1;
    for (size_t d : shape) count *= d;
    std::vector<float> values(count);
    for (size_t i = 0; i < count; ++i) {
        values[i] = base * std::sin(static_cast<float>(i + 1) * 0.37f);
    }
    return Tensor(shape, values);
}

static std::vector<ModelTensor> make_model() {
    std::vector<ModelTensor> t;
    t.emplace_back("tok_embeddings.weight", patterned({8, 4}, 0.15f));
    t.emplace_back("norm.weight", Tensor({4}, 1.0f));
    t.emplace_back("output.weight", patterned({8, 4}, 0.08f));
    const std::string p = "layers.0.";
    t.emplace_back(p + "attention_norm.weight", Tensor({4}, 1.0f));
    t.emplace_back(p + "attention.wq.weight", patterned({4, 4}, 0.10f));
    t.emplace_back(p + "attention.wk.weight", patterned({2, 4}, 0.10f));
    t.emplace_back(p + "attention.wv.weight", patterned({2, 4}, 0.10f));
    t.emplace_back(p + "attention.wo.weight", patterned({4, 4}, 0.10f));
    t.emplace_back(p + "ffn_norm.weight", Tensor({4}, 1.0f));
    t.emplace_back(p + "feed_forward.w1.weight", patterned({4, 8}, 0.08f));
    t.emplace_back(p + "feed_forward.w3.weight", patterned({4, 8}, 0.08f));
    t.emplace_back(p + "feed_forward.w2.weight", patterned({8, 4}, 0.08f));
    return t;
}

static bool near(const std::vector<float>& a, const std::vector<float>& b, float tol) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (!std::isfinite(a[i]) || !std::isfinite(b[i]) || std::fabs(a[i] - b[i]) > tol) return false;
    }
    return true;
}

static bool make_quantized(
    const std::vector<ModelTensor>& source,
    uint8_t bits,
    std::vector<ModelTensor>& float_tensors,
    std::vector<std::pair<std::string, QuantizedTensor>>& quantized
) {
    std::vector<ModelQuantizedTensor> converted;
    std::string error;
    if (!ModelLoader::quantize_tensors(source, bits, float_tensors, converted, &error)) {
        std::cout << "Quantize error: " << error << "\n";
        return false;
    }
    for (auto& item : converted) {
        quantized.emplace_back(item.name, std::move(item.value));
    }
    return true;
}

int main() {
    const ModelConfig config{8, 4, 1, 2, 1, 8, 8};
    const auto full_model = make_model();
    ModelRunner fp_runner;
    std::string error;
    check(fp_runner.initialize(config, full_model, &error), "Initialize FP32 reference model");

    for (uint8_t bits : {static_cast<uint8_t>(8), static_cast<uint8_t>(4)}) {
        std::vector<ModelTensor> float_tensors;
        std::vector<std::pair<std::string, QuantizedTensor>> q_tensors;
        check(make_quantized(full_model, bits, float_tensors, q_tensors),
              bits == 8 ? "Prepare INT8 model weights" : "Prepare INT4 model weights");

        ModelRunner q_runner;
        check(q_runner.initialize_quantized(config, float_tensors, q_tensors, &error),
              bits == 8 ? "Initialize INT8 ModelRunner" : "Initialize INT4 ModelRunner");
        if (!q_runner.ready()) std::cout << "Init error: " << error << "\n";

        std::vector<float> fp_logits, q_logits;
        check(fp_runner.forward({1, 2, 3}, fp_logits, &error), "FP32 reference forward");
        check(q_runner.forward({1, 2, 3}, q_logits, &error),
              bits == 8 ? "INT8 full forward" : "INT4 full forward");
        check(q_logits.size() == config.vocab_size, "Quantized logits shape");
        check(near(fp_logits, q_logits, bits == 8 ? 0.003f : 0.03f),
              bits == 8 ? "INT8 logits close to FP32" : "INT4 logits close to FP32");

        ModelRunnerState state;
        check(q_runner.create_state(state, &error), "Create quantized KV state");
        std::vector<float> cached;
        check(q_runner.forward_cached({1, 2}, state, cached, &error), "Quantized KV prefill");
        check(q_runner.forward_cached({3}, state, cached, &error), "Quantized KV incremental step");
        check(state.processed_tokens() == 3, "Quantized KV token count");
        check(near(cached, q_logits, bits == 8 ? 0.003f : 0.03f),
              "Quantized cached logits match full context");

        // Tied embeddings: omit output.weight and reuse the
        // quantized token embedding matrix for vocabulary projection.
        std::vector<ModelTensor> tied_source;

        for (const auto& item : full_model) {
            if (item.name != "output.weight") {
                tied_source.push_back(item);
            }
        }

        std::vector<ModelTensor> tied_float;
        std::vector<std::pair<std::string, QuantizedTensor>> tied_quantized;

        const bool tied_prepared = make_quantized(
            tied_source, bits, tied_float, tied_quantized
        );

        check(
            tied_prepared,
            bits == 8
                ? "Prepare tied INT8 model"
                : "Prepare tied INT4 model"
        );

        ModelRunner tied_runner;

        check(
            tied_prepared &&
            tied_runner.initialize_quantized(
                config, tied_float, tied_quantized, &error
            ),
            bits == 8
                ? "Initialize tied INT8 ModelRunner"
                : "Initialize tied INT4 ModelRunner"
        );

        std::vector<float> tied_logits;

        check(
            tied_runner.ready() &&
            tied_runner.forward({1, 2, 3}, tied_logits, &error),
            bits == 8
                ? "Tied INT8 forward using embedding projection"
                : "Tied INT4 forward using embedding projection"
        );

        check(
            tied_logits.size() == config.vocab_size,
            "Tied quantized logits vocabulary dimension"
        );

        std::vector<ModelQuantizedTensor> file_quantized;
        for (const auto& item : q_tensors) {
            file_quantized.emplace_back(item.first, item.second);
        }
        const std::string path = bits == 8
            ? "test_model_int8.nmqm" : "test_model_int4.nmqm";
        check(ModelLoader::save_quantized(path, config, float_tensors,
                                          file_quantized, &error),
              bits == 8 ? "Save INT8 mixed model" : "Save INT4 mixed model");
        ModelRunner disk_runner;
        check(disk_runner.load_quantized(path, &error),
              bits == 8 ? "Load INT8 mixed model" : "Load INT4 mixed model");
        std::vector<float> disk_logits;
        check(disk_runner.forward({1, 2, 3}, disk_logits, &error),
              "Forward after quantized model reload");
        check(near(q_logits, disk_logits, 1e-6f),
              "Quantized model reload preserves logits");
        std::remove(path.c_str());
    }

    std::cout << "\nPassed: " << passed << "\nFailed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}

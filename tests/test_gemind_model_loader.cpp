#include "gemind_model_loader.h"
#include "gemind_packager.h"
#include "model_loader.h"
#include "tokenizer.h"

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
        std::cout << "[PASS] " << name << '\n';
    } else {
        ++failed;
        std::cout << "[FAIL] " << name << '\n';
    }
}

static ModelConfig make_config() {
    return ModelConfig{8, 4, 1, 2, 1, 8, 8};
}

static std::vector<ModelTensor> make_model() {
    std::vector<ModelTensor> tensors;

    auto add = [&](const std::string& name,
                   const std::vector<size_t>& shape,
                   float value) {
        tensors.emplace_back(name, Tensor(shape, value));
    };

    add("tok_embeddings.weight", {8, 4}, 0.05f);
    add("norm.weight", {4}, 1.0f);
    add("output.weight", {8, 4}, 0.02f);

    const std::string p = "layers.0.";

    add(p + "attention_norm.weight", {4}, 1.0f);
    add(p + "attention.wq.weight", {4, 4}, 0.05f);
    add(p + "attention.wk.weight", {2, 4}, 0.05f);
    add(p + "attention.wv.weight", {2, 4}, 0.05f);
    add(p + "attention.wo.weight", {4, 4}, 0.05f);

    add(p + "ffn_norm.weight", {4}, 1.0f);
    add(p + "feed_forward.w1.weight", {4, 8}, 0.03f);
    add(p + "feed_forward.w3.weight", {4, 8}, 0.03f);
    add(p + "feed_forward.w2.weight", {8, 4}, 0.03f);

    return tensors;
}

static bool create_tokenizer(const std::string& path) {
    Tokenizer tokenizer;

    tokenizer.add_special_token("<bos>");
    tokenizer.add_special_token("<eos>");
    tokenizer.add_token("hello");
    tokenizer.add_token("world");
    tokenizer.add_token("hi");
    tokenizer.add_token("test");
    tokenizer.add_token("yes");
    tokenizer.add_token("no");

    tokenizer.set_bos_token("<bos>");
    tokenizer.set_eos_token("<eos>");

    return tokenizer.save(path);
}

static void test_fp32() {
    const std::string model_path = "test_runtime_fp32.nm";
    const std::string tokenizer_path = "test_runtime_fp32.nmv";
    const std::string package_path = "test_runtime_fp32.gemind";

    std::string error;

    bool saved = ModelLoader::save(
        model_path, make_config(), make_model(), &error
    );
    check(saved, "Create FP32 model fixture");

    bool tokenizer_saved = create_tokenizer(tokenizer_path);
    check(tokenizer_saved, "Create tokenizer fixture");

    bool packed = saved && tokenizer_saved &&
        GemindPackager::pack_fp32(
            model_path,
            tokenizer_path,
            package_path,
            500000.0,
            0.000001f,
            1,
            &error
        );
    check(packed, "Package FP32 model");

    ModelRunner model;
    Tokenizer tokenizer;

    bool loaded = packed && GemindModelLoader::load(
        package_path, model, tokenizer, &error
    );
    check(loaded, "Load FP32 GEMIND package");

    check(model.ready(), "FP32 runtime model ready");

    check(
        model.config().rope_theta == 500000.0,
        "Runtime applies V2 RoPE theta"
    );

    check(
        model.config().rms_norm_epsilon == 0.000001f,
        "Runtime applies V2 RMSNorm epsilon"
    );

    check(
        model.config().rope_layout == 1,
        "Runtime applies V2 split-half RoPE layout"
    );

    check(
        tokenizer.vocab_size() == 8,
        "FP32 tokenizer loaded"
    );

    std::vector<float> logits;
    check(
        loaded && model.forward({1, 2}, logits, &error),
        "FP32 model forward pass"
    );

    check(
        logits.size() == 8,
        "FP32 logits match vocabulary"
    );

    std::remove(model_path.c_str());
    std::remove(tokenizer_path.c_str());
    std::remove(package_path.c_str());
}

static void test_quantized() {
    const std::string source_path = "test_runtime_source.nm";
    const std::string model_path = "test_runtime_quant.nmqm";
    const std::string tokenizer_path = "test_runtime_quant.nmv";
    const std::string package_path = "test_runtime_quant.gemind";

    std::string error;

    bool source_saved = ModelLoader::save(
        source_path, make_config(), make_model(), &error
    );

    bool tokenizer_saved = create_tokenizer(tokenizer_path);

    ModelConfig config;
    std::vector<ModelTensor> source_tensors;
    std::vector<ModelTensor> float_tensors;
    std::vector<ModelQuantizedTensor> quantized_tensors;

    bool source_loaded = source_saved && ModelLoader::load(
        source_path, config, source_tensors, &error
    );

    bool converted = source_loaded && ModelLoader::quantize_tensors(
        source_tensors,
        8,
        float_tensors,
        quantized_tensors,
        &error
    );

    bool quant_saved = converted && ModelLoader::save_quantized(
        model_path,
        config,
        float_tensors,
        quantized_tensors,
        &error
    );

    check(quant_saved, "Create quantized model fixture");

    bool packed = quant_saved && tokenizer_saved &&
        GemindPackager::pack_quantized(
            model_path, tokenizer_path, package_path, &error
        );
    check(packed, "Package quantized model");

    ModelRunner model;
    Tokenizer tokenizer;

    bool loaded = packed && GemindModelLoader::load(
        package_path, model, tokenizer, &error
    );
    check(loaded, "Load quantized GEMIND package");

    check(model.ready(), "Quantized runtime model ready");

    std::vector<float> logits;
    check(
        loaded && model.forward({1, 2}, logits, &error),
        "Quantized model forward pass"
    );

    check(
        logits.size() == 8,
        "Quantized logits match vocabulary"
    );

    std::remove(source_path.c_str());
    std::remove(model_path.c_str());
    std::remove(tokenizer_path.c_str());
    std::remove(package_path.c_str());
}

static void test_invalid_package() {
    ModelRunner model;
    Tokenizer tokenizer;
    std::string error;

    check(
        !GemindModelLoader::load(
            "missing_runtime_package.gemind",
            model,
            tokenizer,
            &error
        ),
        "Reject missing GEMIND package"
    );

    check(
        !model.ready(),
        "Failed load does not activate model"
    );
}

int main() {
    std::cout << "GeMind Runtime Loader Tests\n";
    std::cout << "===========================\n";

    test_fp32();
    test_quantized();
    test_invalid_package();

    std::cout << "\nPassed: " << passed
              << "\nFailed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}

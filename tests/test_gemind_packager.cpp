#include "gemind_packager.h"
#include "gemind_container.h"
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
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

static void create_test_tokenizer(const std::string& path) {
    Tokenizer tokenizer;

    tokenizer.add_special_token("<user>");
    tokenizer.add_special_token("<assistant>");
    tokenizer.add_token("\n");
    tokenizer.add_token("hi");
    tokenizer.add_token("hello");
    tokenizer.add_token("ok");
    tokenizer.add_token("thanks");
    tokenizer.add_special_token("<eos>");
    tokenizer.set_eos_token("<eos>");

    tokenizer.save(path);
}

static void create_test_model(const std::string& path) {
    ModelConfig config{
        8, 4, 1, 2, 1, 8, 8
    };

    std::vector<ModelTensor> tensors;
    tensors.emplace_back(
        "tok_embeddings.weight",
        Tensor({8, 4}, 0.05f)
    );
    tensors.emplace_back(
        "norm.weight",
        Tensor({4}, 1.0f)
    );

    ModelLoader::save(path, config, tensors);
}

static void test_fp32_package() {
    const std::string model = "test_pack_model.nm";
    const std::string tokenizer = "test_pack_tokenizer.nmv";
    const std::string package = "test_pack_fp32.gemind";

    create_test_model(model);
    create_test_tokenizer(tokenizer);

    std::string error;

    const bool packed = GemindPackager::pack_fp32(
        model, tokenizer, package, &error
    );

    check(packed, "Create FP32 package");

    if (!packed) {
        std::cout << "Reason: " << error << "\n";
    }

    bool valid_fp32 = packed && GemindPackager::validate(package, &error);
    if (!valid_fp32) {
        std::cout << "FP32 validation reason: " << error << "\\n";
    }
    check(valid_fp32, "Validate FP32 package");

    GemindContainer container;

    const bool loaded = container.load(package, &error);

    check(loaded, "Open FP32 package container");

    if (loaded) {
        check(
            container.has_section("MODEL_FP32"),
            "FP32 model section exists"
        );
        check(
            container.has_section("TOKENIZER"),
            "Tokenizer section exists"
        );
        check(
            container.has_section("METADATA"),
            "Metadata section exists"
        );
        check(
            container.sections().size() == 3,
            "FP32 package has three sections"
        );
    }

    std::remove(model.c_str());
    std::remove(tokenizer.c_str());
    std::remove(package.c_str());
}

static void test_quantized_package() {
    const std::string source = "test_pack_source.nm";
    const std::string model = "test_pack_quant.nmqm";
    const std::string tokenizer = "test_pack_quant.nmv";
    const std::string package = "test_pack_quant.gemind";

    create_test_model(source);
    create_test_tokenizer(tokenizer);

    ModelConfig config;
    std::vector<ModelTensor> source_tensors;
    std::vector<ModelTensor> float_tensors;
    std::vector<ModelQuantizedTensor> quantized_tensors;
    std::string error;

    bool loaded = ModelLoader::load(
        source, config, source_tensors, &error
    );

    bool converted = loaded && ModelLoader::quantize_tensors(
        source_tensors,
        8,
        float_tensors,
        quantized_tensors,
        &error
    );

    bool saved = converted && ModelLoader::save_quantized(
        model,
        config,
        float_tensors,
        quantized_tensors,
        &error
    );

    check(saved, "Create mixed quantized model fixture");

    bool packed = saved && GemindPackager::pack_quantized(
        model, tokenizer, package, &error
    );

    check(packed, "Create quantized package");

    if (!packed) {
        std::cout << "Reason: " << error << "\n";
    }

    bool valid_quant = packed && GemindPackager::validate(package, &error);
    if (!valid_quant) {
        std::cout << "Quantized validation reason: " << error << "\\n";
    }
    check(valid_quant, "Validate quantized package");

    GemindContainer container;
    bool opened = container.load(package, &error);

    check(
        opened && container.has_section("MODEL_QUANT"),
        "Quantized model section exists"
    );

    std::remove(source.c_str());
    std::remove(model.c_str());
    std::remove(tokenizer.c_str());
    std::remove(package.c_str());
}


static bool read_binary_file(
    const std::string& path,
    std::vector<uint8_t>& data
) {
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return false;

    std::fseek(file, 0, SEEK_END);
    long size = std::ftell(file);
    std::rewind(file);

    if (size < 0) {
        std::fclose(file);
        return false;
    }

    data.resize(static_cast<size_t>(size));
    bool ok = data.empty() ||
        std::fread(data.data(), 1, data.size(), file) == data.size();

    std::fclose(file);
    return ok;
}

static void test_v2_architecture_metadata() {
    const std::string model = "test_v2_model.nm";
    const std::string tokenizer = "test_v2_tokenizer.nmv";
    const std::string package = "test_v2_architecture.gemind";

    create_test_model(model);
    create_test_tokenizer(tokenizer);

    std::string error;

    const double expected_theta = 500000.0;
    const float expected_epsilon = 0.000001f;
    const uint32_t expected_layout = 1;

    bool packed = GemindPackager::pack_fp32(
        model,
        tokenizer,
        package,
        expected_theta,
        expected_epsilon,
        expected_layout,
        &error
    );

    check(packed, "Create V2 package with custom architecture");

    bool valid = packed && GemindPackager::validate(package, &error);
    check(valid, "Validate V2 custom architecture metadata");

    double theta = 0.0;
    float epsilon = 0.0f;
    uint32_t layout = 99;

    bool read = valid && GemindPackager::read_architecture(
        package, theta, epsilon, layout, &error
    );

    check(read, "Read V2 architecture metadata");
    check(theta == expected_theta, "V2 RoPE theta preserved");
    check(epsilon == expected_epsilon, "V2 RMSNorm epsilon preserved");
    check(layout == expected_layout, "V2 RoPE layout preserved");

    std::remove(model.c_str());
    std::remove(tokenizer.c_str());
    std::remove(package.c_str());
}

static void test_v1_backward_compatibility() {
    const std::string model = "test_v1_model.nm";
    const std::string tokenizer = "test_v1_tokenizer.nmv";
    const std::string package = "test_v1_compatibility.gemind";

    create_test_model(model);
    create_test_tokenizer(tokenizer);

    std::vector<uint8_t> model_data;
    std::vector<uint8_t> tokenizer_data;
    std::string error;

    bool files_ok =
        read_binary_file(model, model_data) &&
        read_binary_file(tokenizer, tokenizer_data);

    check(files_ok, "Read V1 compatibility fixtures");

    const std::string metadata =
        "GEMIND_PACKAGE_1\n"
        "model_type=fp32\n"
        "container_version=1\n"
        "model_format_version=1\n"
        "tokenizer_format=GEMIND_VOCAB_1\n"
        "vocab_size=8\n"
        "hidden_size=4\n"
        "num_layers=1\n"
        "num_heads=2\n"
        "num_kv_heads=1\n"
        "intermediate_size=8\n"
        "context_length=8\n"
        "tokenizer_vocab_size=8\n";

    std::vector<uint8_t> metadata_data(
        metadata.begin(), metadata.end()
    );

    GemindContainer container;

    bool created = files_ok &&
        container.add_section("MODEL_FP32", model_data, 1, &error) &&
        container.add_section("TOKENIZER", tokenizer_data, 1, &error) &&
        container.add_section("METADATA", metadata_data, 1, &error) &&
        container.save(package, &error);

    check(created, "Create legacy V1 package");

    bool valid = created && GemindPackager::validate(package, &error);
    if (!valid) {
        std::cout << "V1 validation reason: " << error << "\n";
    }
    check(valid, "Validate legacy V1 package");

    double theta = 0.0;
    float epsilon = 0.0f;
    uint32_t layout = 99;

    bool read = valid && GemindPackager::read_architecture(
        package, theta, epsilon, layout, &error
    );

    check(read, "Read V1 architecture defaults");
    check(theta == 10000.0, "V1 default RoPE theta");
    check(epsilon == 1e-5f, "V1 default RMSNorm epsilon");
    check(layout == 0, "V1 default RoPE layout");

    std::remove(model.c_str());
    std::remove(tokenizer.c_str());
    std::remove(package.c_str());
}

static void test_invalid_package() {
    std::string error;

    check(
        !GemindPackager::validate(
            "file_that_does_not_exist.gemind",
            &error
        ),
        "Reject missing package"
    );
}

int main() {
    std::cout << "GeMind Model Packager Tests\n";

    test_fp32_package();
    test_quantized_package();
    test_v2_architecture_metadata();
    test_v1_backward_compatibility();
    test_invalid_package();

    std::cout << "\nPassed: " << passed
              << "\nFailed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

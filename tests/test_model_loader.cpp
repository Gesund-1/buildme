#include <algorithm>
#include "model_loader.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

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

ModelConfig make_config() {
    ModelConfig config;

    config.vocab_size = 32000;
    config.hidden_size = 128;
    config.num_layers = 4;
    config.num_heads = 4;
    config.num_kv_heads = 2;
    config.intermediate_size = 352;
    config.context_length = 512;

    return config;
}

void test_config_validation() {
    ModelConfig config = make_config();

    check(
        ModelLoader::validate_config(config),
        "Valid model configuration"
    );

    config.num_heads = 0;

    check(
        !ModelLoader::validate_config(config),
        "Reject zero attention heads"
    );

    config = make_config();
    config.hidden_size = 127;

    check(
        !ModelLoader::validate_config(config),
        "Reject incompatible hidden size"
    );

    config = make_config();
    config.num_kv_heads = 3;

    check(
        !ModelLoader::validate_config(config),
        "Reject incompatible KV heads"
    );
}

void test_save_load() {
    const std::string path = "build/test_model.nm";

    ModelConfig original_config = make_config();

    std::vector<ModelTensor> original_tensors;

    original_tensors.emplace_back(
        "embedding.weight",
        Tensor(
            {2, 3},
            std::vector<float>{
                0.1f, 0.2f, 0.3f,
                0.4f, 0.5f, 0.6f
            }
        )
    );

    original_tensors.emplace_back(
        "attention_norm.weight",
        Tensor(
            {3},
            std::vector<float>{
                1.0f, 1.1f, 1.2f
            }
        )
    );

    std::string error;

    bool saved = ModelLoader::save(
        path,
        original_config,
        original_tensors,
        &error
    );

    check(saved, "Model save");

    // Verify the new GeMind model magic.
    {
        std::ifstream input(path, std::ios::binary);
        char magic[8] = {};
        input.read(magic, sizeof(magic));
        check(
            input && std::string(magic, 7) == "GEMIND1",
            "New GeMind model magic"
        );
    }

    // Verify legacy NanoMind model compatibility.
    {
        std::ifstream input(path, std::ios::binary);
        std::vector<char> bytes(
            (std::istreambuf_iterator<char>(input)),
            std::istreambuf_iterator<char>()
        );

        const std::string legacy_magic("NANOMD1\0", 8);
        if (bytes.size() >= 8) {
            std::copy(
                legacy_magic.begin(),
                legacy_magic.end(),
                bytes.begin()
            );
        }

        const std::string legacy_path = "build/test_model_legacy.nm";
        std::ofstream output(
            legacy_path,
            std::ios::binary
        );
        output.write(bytes.data(), bytes.size());
        output.close();

        ModelConfig legacy_config;
        std::vector<ModelTensor> legacy_tensors;

        check(
            ModelLoader::load(
                legacy_path,
                legacy_config,
                legacy_tensors,
                &error
            ),
            "Legacy NanoMind model load"
        );

        check(
            legacy_tensors.size() == original_tensors.size(),
            "Legacy model tensor count"
        );

        std::remove(legacy_path.c_str());
    }

    // Verify the quantized model container and its legacy magic.
    {
        std::vector<ModelTensor> float_tensors;
        std::vector<ModelQuantizedTensor> quantized_tensors;

        bool quantized = ModelLoader::quantize_tensors(
            original_tensors,
            8,
            float_tensors,
            quantized_tensors,
            &error
        );

        check(quantized, "Prepare quantized model");

        if (quantized) {
            const std::string quant_path = "build/test_model.nmqm";
            const std::string legacy_path =
                "build/test_model_legacy.nmqm";

            bool quant_saved = ModelLoader::save_quantized(
                quant_path,
                original_config,
                float_tensors,
                quantized_tensors,
                &error
            );

            check(quant_saved, "Save quantized model");

            if (quant_saved) {
                std::ifstream input(quant_path, std::ios::binary);
                std::vector<char> bytes(
                    (std::istreambuf_iterator<char>(input)),
                    std::istreambuf_iterator<char>()
                );

                const std::string legacy_magic("NANOMQ1\0", 8);
                if (bytes.size() >= 8) {
                    std::copy(
                        legacy_magic.begin(),
                        legacy_magic.end(),
                        bytes.begin()
                    );
                }

                std::ofstream output(
                    legacy_path,
                    std::ios::binary
                );
                output.write(bytes.data(), bytes.size());
                output.close();

                ModelConfig legacy_config;
                std::vector<ModelTensor> legacy_float;
                std::vector<ModelQuantizedTensor> legacy_quantized;

                check(
                    ModelLoader::load_quantized(
                        legacy_path,
                        legacy_config,
                        legacy_float,
                        legacy_quantized,
                        &error
                    ),
                    "Legacy quantized model load"
                );

                std::remove(quant_path.c_str());
                std::remove(legacy_path.c_str());
            }
        }
    }

    ModelConfig loaded_config;

    std::vector<ModelTensor> loaded_tensors;

    bool loaded = ModelLoader::load(
        path,
        loaded_config,
        loaded_tensors,
        &error
    );

    check(loaded, "Model load");

    if (loaded) {
        check(
            loaded_config.vocab_size == original_config.vocab_size &&
            loaded_config.hidden_size == original_config.hidden_size &&
            loaded_config.num_layers == original_config.num_layers &&
            loaded_config.num_heads == original_config.num_heads &&
            loaded_config.num_kv_heads == original_config.num_kv_heads &&
            loaded_config.intermediate_size == original_config.intermediate_size &&
            loaded_config.context_length == original_config.context_length,
            "Model configuration preserved"
        );

        check(
            loaded_tensors.size() == original_tensors.size(),
            "Tensor count preserved"
        );

        if (loaded_tensors.size() == 2) {
            check(
                loaded_tensors[0].name == "embedding.weight",
                "First tensor name preserved"
            );

            check(
                loaded_tensors[0].value.shape() ==
                    original_tensors[0].value.shape(),
                "Tensor shape preserved"
            );

            check(
                loaded_tensors[0].value.data() ==
                    original_tensors[0].value.data(),
                "Tensor weights preserved"
            );

            check(
                loaded_tensors[1].name == "attention_norm.weight" &&
                loaded_tensors[1].value.data() ==
                    original_tensors[1].value.data(),
                "Second tensor preserved"
            );
        }
    } else {
        std::cout << "Load error: " << error << "\n";
    }

    std::remove(path.c_str());
}

void test_invalid_file() {
    ModelConfig config;
    std::vector<ModelTensor> tensors;
    std::string error;

    check(
        !ModelLoader::load(
            "build/does_not_exist.nm",
            config,
            tensors,
            &error
        ),
        "Reject missing model file"
    );
}

void test_corrupted_magic() {
    const std::string path = "build/corrupt_model.nm";

    {
        std::ofstream file(path, std::ios::binary);
        file << "INVALID!";
        file.close();
    }

    ModelConfig config;
    std::vector<ModelTensor> tensors;
    std::string error;

    check(
        !ModelLoader::load(path, config, tensors, &error),
        "Reject invalid model magic"
    );

    std::remove(path.c_str());
}

void test_duplicate_names() {
    ModelConfig config = make_config();

    std::vector<ModelTensor> tensors;

    tensors.emplace_back(
        "duplicate",
        Tensor({2}, std::vector<float>{1.0f, 2.0f})
    );

    tensors.emplace_back(
        "duplicate",
        Tensor({2}, std::vector<float>{3.0f, 4.0f})
    );

    check(
        !ModelLoader::save(
            "build/duplicate_model.nm",
            config,
            tensors
        ),
        "Reject duplicate tensor names"
    );

    std::remove("build/duplicate_model.nm");
}

int main() {
    std::cout << "NanoMind Model Loader Tests\n";
    std::cout << "===========================\n";

    test_config_validation();
    test_save_load();
    test_invalid_file();
    test_corrupted_magic();
    test_duplicate_names();

    std::cout << "\n===========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

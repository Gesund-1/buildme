#include "model_loader.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Usage: gemind_quantize <input.nm> <output.nmqm> <8|4>\n";
        return 2;
    }

    const std::string input_path = argv[1];
    const std::string output_path = argv[2];
    const std::string bits_text = argv[3];
    if (bits_text != "8" && bits_text != "4") {
        std::cerr << "Quantization bits must be 8 or 4\n";
        return 2;
    }
    const uint8_t bits = bits_text == "8" ? 8 : 4;

    ModelConfig config;
    std::vector<ModelTensor> original;
    std::string error;
    if (!ModelLoader::load(input_path, config, original, &error)) {
        std::cerr << "Model load failed: " << error << "\n";
        return 1;
    }

    std::vector<ModelTensor> float_tensors;
    std::vector<ModelQuantizedTensor> quantized_tensors;
    if (!ModelLoader::quantize_tensors(
            original, bits, float_tensors, quantized_tensors, &error)) {
        std::cerr << "Quantization failed: " << error << "\n";
        return 1;
    }

    if (!ModelLoader::save_quantized(
            output_path, config, float_tensors, quantized_tensors, &error)) {
        std::cerr << "Quantized model save failed: " << error << "\n";
        return 1;
    }

    uint64_t original_bytes = 0;
    uint64_t quantized_bytes = 0;
    for (const auto& item : original) {
        original_bytes += static_cast<uint64_t>(item.value.numel()) * sizeof(float);
    }
    for (const auto& item : float_tensors) {
        quantized_bytes += static_cast<uint64_t>(item.value.numel()) * sizeof(float);
    }
    for (const auto& item : quantized_tensors) {
        quantized_bytes += item.value.storage_bytes() + sizeof(float);
    }

    const double ratio = original_bytes == 0
        ? 0.0
        : 100.0 * static_cast<double>(quantized_bytes) /
          static_cast<double>(original_bytes);

    std::cout << "GeMind quantization complete\n";
    std::cout << "Format: " << (bits == 8 ? "INT8" : "INT4") << "\n";
    std::cout << "FP32 tensors retained: " << float_tensors.size() << "\n";
    std::cout << "Quantized tensors: " << quantized_tensors.size() << "\n";
    std::cout << "Original tensor storage: " << original_bytes << " bytes\n";
    std::cout << "Quantized tensor storage: " << quantized_bytes << " bytes\n";
    std::cout << "Storage ratio: " << ratio << "% (tensor payload estimate)\n";
    std::cout << "Output: " << output_path << "\n";
    return 0;
}

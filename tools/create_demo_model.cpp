#include "model_loader.h"

#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static void add_weight(
    std::vector<ModelTensor>& tensors,
    const std::string& name,
    const std::vector<size_t>& shape,
    float value
) {
    tensors.emplace_back(name, Tensor(shape, value));
}

static void add_pattern_weight(
    std::vector<ModelTensor>& tensors,
    const std::string& name,
    const std::vector<size_t>& shape,
    float scale,
    int seed
) {
    std::vector<float> values;
    size_t total = 1;

    for (size_t dim : shape) total *= dim;
    values.reserve(total);

    const size_t columns = shape.back();

    for (size_t i = 0; i < total; ++i) {
        const size_t row = i / columns;
        const size_t col = i % columns;

        const int pattern = static_cast<int>(
            ((row + 1) * (col + 3) + seed) % 13
        ) - 6;

        float value = static_cast<float>(pattern) * scale;

        if (name == "output.weight") {
            if (row == 4) value *= 3.0f;
            if (row == 7) value = 0.0f;
        }

        values.push_back(value);
    }

    tensors.emplace_back(name, Tensor(shape, values));
}

int main(int argc, char** argv) {
    const std::string output =
        argc > 1 ? argv[1] : "model.nm";

    ModelConfig config{
        8,  // vocab_size
        4,  // hidden_size
        1,  // num_layers
        2,  // num_heads
        1,  // num_kv_heads
        8,  // intermediate_size
        8   // context_length
    };

    std::vector<ModelTensor> tensors;

    add_pattern_weight(
        tensors, "tok_embeddings.weight",
        {8, 4}, 0.035f, 1
    );

    add_weight(
        tensors, "norm.weight",
        {4}, 1.0f
    );

    add_pattern_weight(
        tensors, "output.weight",
        {8, 4}, 0.06f, 4
    );

    const std::string prefix = "layers.0.";

    add_weight(
        tensors, prefix + "attention_norm.weight",
        {4}, 1.0f
    );

    add_weight(
        tensors, prefix + "attention.wq.weight",
        {4, 4}, 0.05f
    );

    add_weight(
        tensors, prefix + "attention.wk.weight",
        {2, 4}, 0.05f
    );

    add_weight(
        tensors, prefix + "attention.wv.weight",
        {2, 4}, 0.05f
    );

    add_weight(
        tensors, prefix + "attention.wo.weight",
        {4, 4}, 0.05f
    );

    add_weight(
        tensors, prefix + "ffn_norm.weight",
        {4}, 1.0f
    );

    add_weight(
        tensors, prefix + "feed_forward.w1.weight",
        {4, 8}, 0.03f
    );

    add_weight(
        tensors, prefix + "feed_forward.w3.weight",
        {4, 8}, 0.03f
    );

    add_weight(
        tensors, prefix + "feed_forward.w2.weight",
        {8, 4}, 0.03f
    );

    std::string error;

    if (!ModelLoader::save(
            output, config, tensors, &error)) {
        std::cerr << "Model save failed: "
                  << error << "\n";
        return 1;
    }

    std::cout << "Demo model created\n";
    std::cout << "File: " << output << "\n";
    std::cout << "Tensors: " << tensors.size() << "\n";
    std::cout << "Vocabulary: " << config.vocab_size << "\n";
    std::cout << "Hidden size: " << config.hidden_size << "\n";
    std::cout << "Layers: " << config.num_layers << "\n";

    return 0;
}

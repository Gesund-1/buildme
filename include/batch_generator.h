#ifndef NANOMIND_BATCH_GENERATOR_H
#define NANOMIND_BATCH_GENERATOR_H

#include "tokenized_dataset.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nm {
namespace data {

struct BatchGeneratorConfig {
    size_t batch_size = 4;
    int pad_token_id = 0;
    bool shuffle = false;
    bool drop_last = false;
    uint32_t seed = 42;
};

struct TrainingBatch {
    std::vector<std::vector<int>> input_ids;
    std::vector<std::vector<int>> attention_mask;
    std::vector<size_t> sample_indices;

    size_t batch_size() const;
    size_t sequence_length() const;
};

class BatchGenerator {
public:
    BatchGenerator();

    bool generate(
        const TokenizedDataset& dataset,
        const BatchGeneratorConfig& config,
        std::vector<TrainingBatch>& batches,
        std::string* error = nullptr
    ) const;
};

}
}

#endif

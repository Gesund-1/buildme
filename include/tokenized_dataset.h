#ifndef NANOMIND_TOKENIZED_DATASET_H
#define NANOMIND_TOKENIZED_DATASET_H

#include "dataset.h"
#include "tokenizer_training.h"

#include <cstddef>
#include <string>
#include <vector>

namespace nm {
namespace data {

struct TokenizationConfig {
    bool add_bos = true;
    bool add_eos = true;
    size_t max_samples = 0;
    size_t max_tokens_per_sample = 0;
};

class TokenizedDataset {
public:
    TokenizedDataset();

    bool tokenize(
        const Dataset& dataset,
        const TokenizerTrainer& trainer,
        const TokenizationConfig& config =
            TokenizationConfig(),
        std::string* error = nullptr
    );

    bool save(
        const std::string& path,
        std::string* error = nullptr
    ) const;

    bool load(
        const std::string& path,
        size_t vocabulary_size,
        std::string* error = nullptr
    );

    void clear();

    size_t size() const;
    size_t total_tokens() const;
    bool empty() const;

    const std::vector<int>& at(size_t index) const;
    const std::vector<std::vector<int>>& samples() const;

private:
    std::vector<std::vector<int>> samples_;
    size_t total_tokens_;
};

}
}

#endif

#ifndef NANOMIND_TOKENIZER_TRAINING_H
#define NANOMIND_TOKENIZER_TRAINING_H

#include "dataset.h"
#include "text_preprocessor.h"
#include "vocabulary_builder.h"
#include "tokenizer.h"

#include <string>
#include <vector>

namespace nm {
namespace data {

struct TokenizerTrainingConfig {
    TextPreprocessorConfig preprocessing;
    VocabularyConfig vocabulary;

    bool add_bos = true;
    bool add_eos = true;
    bool add_unk = true;

    std::string bos_token = "<bos>";
    std::string eos_token = "<eos>";
    std::string unk_token = "<unk>";
};

class TokenizerTrainer {
public:
    TokenizerTrainer();

    bool train(
        const Dataset& dataset,
        const TokenizerTrainingConfig& config =
            TokenizerTrainingConfig(),
        std::string* error = nullptr
    );

    bool save(const std::string& path) const;

    bool load(const std::string& path);

    std::vector<int> encode(
        const std::string& text,
        bool add_bos = false,
        bool add_eos = false
    ) const;

    std::string decode(
        const std::vector<int>& ids,
        bool skip_special_tokens = true
    ) const;

    const Tokenizer& tokenizer() const;

    bool trained() const;

    size_t vocabulary_size() const;

private:
    Tokenizer tokenizer_;
    TextPreprocessor preprocessor_;
    bool trained_;
};

}
}

#endif

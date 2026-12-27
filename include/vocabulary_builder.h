#ifndef NANOMIND_VOCABULARY_BUILDER_H
#define NANOMIND_VOCABULARY_BUILDER_H

#include "dataset.h"
#include "tokenizer.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace nm {
namespace data {

struct VocabularyConfig {
    size_t min_frequency = 1;
    size_t max_vocabulary_size = 10000;
    bool enable_byte_fallback = true;
};

struct VocabularyEntry {
    std::string token;
    size_t frequency = 0;
};

class VocabularyBuilder {
public:
    explicit VocabularyBuilder(
        const VocabularyConfig& config = VocabularyConfig()
    );

    bool build(
        const Dataset& dataset,
        Tokenizer& tokenizer,
        std::string* error = nullptr
    );

    bool build_samples(
        const std::vector<std::string>& samples,
        Tokenizer& tokenizer,
        std::string* error = nullptr
    );

    const std::vector<VocabularyEntry>& entries() const;
    size_t unique_tokens() const;
    size_t added_tokens() const;

private:
    VocabularyConfig config_;
    std::vector<VocabularyEntry> entries_;
    size_t added_tokens_;

    void count_text(
        const std::string& text,
        std::unordered_map<std::string, size_t>& frequencies
    ) const;
};

}
}

#endif

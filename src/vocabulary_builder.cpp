#include "vocabulary_builder.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <stdexcept>

namespace nm {
namespace data {

VocabularyBuilder::VocabularyBuilder(
    const VocabularyConfig& config
)
    : config_(config),
      added_tokens_(0) {}

void VocabularyBuilder::count_text(
    const std::string& text,
    std::unordered_map<std::string, size_t>& frequencies
) const {
    size_t position = 0;

    while (position < text.size()) {
        while (position < text.size() &&
               std::isspace(
                   static_cast<unsigned char>(text[position]))) {
            ++position;
        }

        size_t start = position;

        while (position < text.size() &&
               !std::isspace(
                   static_cast<unsigned char>(text[position]))) {
            ++position;
        }

        if (position > start) {
            ++frequencies[text.substr(start, position - start)];
        }
    }
}

bool VocabularyBuilder::build(
    const Dataset& dataset,
    Tokenizer& tokenizer,
    std::string* error
) {
    return build_samples(dataset.samples(), tokenizer, error);
}

bool VocabularyBuilder::build_samples(
    const std::vector<std::string>& samples,
    Tokenizer& tokenizer,
    std::string* error
) {
    try {
        if (samples.empty()) {
            throw std::runtime_error("Dataset is empty");
        }

        if (config_.min_frequency == 0) {
            throw std::runtime_error(
                "Minimum frequency must be greater than zero"
            );
        }

        if (config_.max_vocabulary_size == 0) {
            throw std::runtime_error(
                "Maximum vocabulary size must be greater than zero"
            );
        }

        std::unordered_map<std::string, size_t> frequencies;

        for (const std::string& sample : samples) {
            count_text(sample, frequencies);
        }

        std::vector<VocabularyEntry> candidates;
        candidates.reserve(frequencies.size());

        for (const auto& item : frequencies) {
            if (item.second < config_.min_frequency) {
                continue;
            }

            candidates.push_back({
                item.first,
                item.second
            });
        }

        std::sort(
            candidates.begin(),
            candidates.end(),
            [](const VocabularyEntry& a,
               const VocabularyEntry& b) {
                if (a.frequency != b.frequency) {
                    return a.frequency > b.frequency;
                }

                return a.token < b.token;
            }
        );

        if (candidates.size() > config_.max_vocabulary_size) {
            candidates.resize(config_.max_vocabulary_size);
        }

        size_t added = 0;

        for (const VocabularyEntry& entry : candidates) {
            if (!tokenizer.contains(entry.token)) {
                tokenizer.add_token(entry.token);
                ++added;
            }
        }

        if (config_.enable_byte_fallback) {
            tokenizer.enable_byte_fallback();
        }

        entries_.swap(candidates);
        added_tokens_ = added;

        if (error) {
            error->clear();
        }

        return true;
    } catch (const std::exception& e) {
        if (error) {
            *error = e.what();
        }

        return false;
    }
}

const std::vector<VocabularyEntry>&
VocabularyBuilder::entries() const {
    return entries_;
}

size_t VocabularyBuilder::unique_tokens() const {
    return entries_.size();
}

size_t VocabularyBuilder::added_tokens() const {
    return added_tokens_;
}

}
}

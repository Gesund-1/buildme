#include "tokenizer_training.h"

#include <exception>
#include <stdexcept>
#include <utility>

namespace nm {
namespace data {

TokenizerTrainer::TokenizerTrainer()
    : trained_(false) {}

bool TokenizerTrainer::train(
    const Dataset& dataset,
    const TokenizerTrainingConfig& config,
    std::string* error
) {
    try {
        if (dataset.empty()) {
            throw std::runtime_error("Dataset is empty");
        }

        if (config.add_bos && config.bos_token.empty()) {
            throw std::runtime_error("BOS token is empty");
        }

        if (config.add_eos && config.eos_token.empty()) {
            throw std::runtime_error("EOS token is empty");
        }

        if (config.add_unk && config.unk_token.empty()) {
            throw std::runtime_error("UNK token is empty");
        }

        TextPreprocessor preprocessor(config.preprocessing);

        std::vector<std::string> processed_samples;
        processed_samples.reserve(dataset.size());

        for (const std::string& sample : dataset.samples()) {
            std::string processed = preprocessor.process(sample);

            if (!processed.empty()) {
                processed_samples.push_back(std::move(processed));
            }
        }

        if (processed_samples.empty()) {
            throw std::runtime_error(
                "No non-empty samples after preprocessing"
            );
        }

        Tokenizer candidate;
        VocabularyBuilder builder(config.vocabulary);

        if (!builder.build_samples(
                processed_samples,
                candidate,
                error)) {
            return false;
        }

        if (config.add_bos) {
            candidate.set_bos_token(config.bos_token);
        }

        if (config.add_eos) {
            candidate.set_eos_token(config.eos_token);
        }

        if (config.add_unk) {
            candidate.set_unk_token(config.unk_token);
        }

        tokenizer_ = candidate;
        preprocessor_ = preprocessor;
        trained_ = true;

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

bool TokenizerTrainer::save(const std::string& path) const {
    if (!trained_) {
        return false;
    }

    return tokenizer_.save(path);
}

bool TokenizerTrainer::load(const std::string& path) {
    Tokenizer candidate;

    if (!candidate.load(path)) {
        return false;
    }

    tokenizer_ = candidate;
    trained_ = true;

    return true;
}

std::vector<int> TokenizerTrainer::encode(
    const std::string& text,
    bool add_bos,
    bool add_eos
) const {
    if (!trained_) {
        throw std::runtime_error("Tokenizer is not trained");
    }

    std::string processed = preprocessor_.process(text);

    return tokenizer_.encode(processed, add_bos, add_eos);
}

std::string TokenizerTrainer::decode(
    const std::vector<int>& ids,
    bool skip_special_tokens
) const {
    if (!trained_) {
        throw std::runtime_error("Tokenizer is not trained");
    }

    return tokenizer_.decode(ids, skip_special_tokens);
}

const Tokenizer& TokenizerTrainer::tokenizer() const {
    return tokenizer_;
}

bool TokenizerTrainer::trained() const {
    return trained_;
}

size_t TokenizerTrainer::vocabulary_size() const {
    return tokenizer_.vocab_size();
}

}
}

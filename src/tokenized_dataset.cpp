#include "tokenized_dataset.h"

#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace nm {
namespace data {

TokenizedDataset::TokenizedDataset()
    : total_tokens_(0) {}

bool TokenizedDataset::tokenize(
    const Dataset& dataset,
    const TokenizerTrainer& trainer,
    const TokenizationConfig& config,
    std::string* error
) {
    try {
        if (dataset.empty()) {
            throw std::runtime_error("Dataset is empty");
        }

        if (!trainer.trained()) {
            throw std::runtime_error("Tokenizer is not trained");
        }

        std::vector<std::vector<int>> result;
        size_t total = 0;
        size_t limit = config.max_samples == 0
            ? dataset.size()
            : config.max_samples;

        for (size_t i = 0;
             i < dataset.size() && result.size() < limit;
             ++i) {

            std::vector<int> ids = trainer.encode(
                dataset.at(i),
                config.add_bos,
                config.add_eos
            );

            if (config.max_tokens_per_sample > 0 &&
                ids.size() > config.max_tokens_per_sample) {
                ids.resize(config.max_tokens_per_sample);
            }

            if (ids.size() >
                std::numeric_limits<size_t>::max() - total) {
                throw std::runtime_error("Token count overflow");
            }

            total += ids.size();
            result.push_back(std::move(ids));
        }

        if (result.empty()) {
            throw std::runtime_error("No tokenized samples");
        }

        samples_.swap(result);
        total_tokens_ = total;

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool TokenizedDataset::save(
    const std::string& path,
    std::string* error
) const {
    try {
        if (samples_.empty()) {
            throw std::runtime_error("Tokenized dataset is empty");
        }

        std::ofstream file(path);

        if (!file.is_open()) {
            throw std::runtime_error("Cannot open output file");
        }

        file << "GEMIND_TOKENIZED_1\n";
        file << samples_.size() << "\n";

        for (const auto& sample : samples_) {
            file << sample.size();

            for (int id : sample) {
                file << " " << id;
            }

            file << "\n";
        }

        file.flush();

        if (!file.good()) {
            throw std::runtime_error("Failed writing tokenized dataset");
        }

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool TokenizedDataset::load(
    const std::string& path,
    size_t vocabulary_size,
    std::string* error
) {
    try {
        if (vocabulary_size == 0) {
            throw std::runtime_error("Vocabulary size is zero");
        }

        std::ifstream file(path);

        if (!file.is_open()) {
            throw std::runtime_error("Cannot open input file");
        }

        std::string header;

        if (!std::getline(file, header) ||
            (header != "GEMIND_TOKENIZED_1" && header != "NANOMIND_TOKENIZED_1")) {
            throw std::runtime_error("Invalid tokenized dataset header");
        }

        size_t count = 0;

        if (!(file >> count) || count == 0 || count > 10000000) {
            throw std::runtime_error("Invalid sample count");
        }

        std::vector<std::vector<int>> result;
        result.reserve(count);

        size_t total = 0;

        for (size_t i = 0; i < count; ++i) {
            size_t token_count = 0;

            if (!(file >> token_count) ||
                token_count > 100000000) {
                throw std::runtime_error("Invalid token count");
            }

            if (token_count >
                std::numeric_limits<size_t>::max() - total) {
                throw std::runtime_error("Token count overflow");
            }

            std::vector<int> sample;
            sample.reserve(token_count);

            for (size_t j = 0; j < token_count; ++j) {
                long long id = -1;

                if (!(file >> id) ||
                    id < 0 ||
                    static_cast<unsigned long long>(id) >=
                        vocabulary_size ||
                    id > std::numeric_limits<int>::max()) {
                    throw std::runtime_error("Invalid token ID");
                }

                sample.push_back(static_cast<int>(id));
            }

            total += token_count;
            result.push_back(std::move(sample));
        }

        std::string extra;

        if (file >> extra) {
            throw std::runtime_error("Unexpected trailing data");
        }

        samples_.swap(result);
        total_tokens_ = total;

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

void TokenizedDataset::clear() {
    samples_.clear();
    total_tokens_ = 0;
}

size_t TokenizedDataset::size() const {
    return samples_.size();
}

size_t TokenizedDataset::total_tokens() const {
    return total_tokens_;
}

bool TokenizedDataset::empty() const {
    return samples_.empty();
}

const std::vector<int>& TokenizedDataset::at(
    size_t index
) const {
    return samples_.at(index);
}

const std::vector<std::vector<int>>&
TokenizedDataset::samples() const {
    return samples_;
}

}
}

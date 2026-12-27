#include "batch_generator.h"

#include <algorithm>
#include <numeric>
#include <random>
#include <stdexcept>
#include <utility>
#include <string>

namespace nm {
namespace data {

size_t TrainingBatch::batch_size() const {
    return input_ids.size();
}

size_t TrainingBatch::sequence_length() const {
    return input_ids.empty() ? 0 : input_ids.front().size();
}

BatchGenerator::BatchGenerator() = default;

bool BatchGenerator::generate(
    const TokenizedDataset& dataset,
    const BatchGeneratorConfig& config,
    std::vector<TrainingBatch>& batches,
    std::string* error
) const {
    try {
        if (dataset.empty()) {
            throw std::runtime_error("Tokenized dataset is empty");
        }

        if (config.batch_size == 0) {
            throw std::runtime_error("Batch size must be greater than zero");
        }

        if (config.pad_token_id < 0) {
            throw std::runtime_error("Padding token ID cannot be negative");
        }

        std::vector<size_t> indices(dataset.size());
        std::iota(indices.begin(), indices.end(), 0);

        if (config.shuffle) {
            std::mt19937 rng(config.seed);
            std::shuffle(indices.begin(), indices.end(), rng);
        }

        std::vector<TrainingBatch> result;

        for (size_t start = 0;
             start < indices.size();
             start += config.batch_size) {

            const size_t remaining = indices.size() - start;

            if (config.drop_last && remaining < config.batch_size) {
                break;
            }

            const size_t current_size =
                std::min(config.batch_size, remaining);

            size_t max_length = 0;

            for (size_t i = 0; i < current_size; ++i) {
                const auto& sample = dataset.at(indices[start + i]);

                for (int id : sample) {
                    if (id < 0) {
                        throw std::runtime_error(
                            "Dataset contains a negative token ID"
                        );
                    }
                }

                max_length = std::max(max_length, sample.size());
            }

            if (max_length == 0) {
                throw std::runtime_error(
                    "Batch contains only empty token sequences"
                );
            }

            TrainingBatch batch;
            batch.input_ids.reserve(current_size);
            batch.attention_mask.reserve(current_size);
            batch.sample_indices.reserve(current_size);

            for (size_t i = 0; i < current_size; ++i) {
                const size_t sample_index = indices[start + i];
                const auto& sample = dataset.at(sample_index);

                std::vector<int> input(
                    max_length,
                    config.pad_token_id
                );

                std::vector<int> mask(max_length, 0);

                for (size_t j = 0; j < sample.size(); ++j) {
                    input[j] = sample[j];
                    mask[j] = 1;
                }

                batch.input_ids.push_back(std::move(input));
                batch.attention_mask.push_back(std::move(mask));
                batch.sample_indices.push_back(sample_index);
            }

            result.push_back(std::move(batch));
        }

        if (result.empty()) {
            throw std::runtime_error("No batches were generated");
        }

        batches.swap(result);

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

}
}

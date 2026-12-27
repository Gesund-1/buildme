#include "batch_generator.h"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm::data;

        {
            std::ofstream file("build/batch_source.txt");
            file << "halo\n";
            file << "halo dunia\n";
            file << "nano mind sedang belajar\n";
            file << "Indonesia\n";
            file << "belajar AI lokal\n";
        }

        Dataset dataset;
        std::string error;

        check(
            dataset.load("build/batch_source.txt", DatasetConfig(), &error),
            "Dataset loading failed"
        );

        TokenizerTrainingConfig training_config;
        training_config.vocabulary.enable_byte_fallback = true;

        TokenizerTrainer trainer;

        check(
            trainer.train(dataset, training_config, &error),
            "Tokenizer training failed"
        );

        TokenizedDataset tokenized;
        TokenizationConfig tokenization_config;

        check(
            tokenized.tokenize(
                dataset,
                trainer,
                tokenization_config,
                &error
            ),
            "Tokenization failed"
        );

        BatchGenerator generator;
        BatchGeneratorConfig config;
        config.batch_size = 2;
        config.pad_token_id = trainer.tokenizer().unk_id();

        std::vector<TrainingBatch> batches;

        check(
            generator.generate(tokenized, config, batches, &error),
            "Batch generation failed"
        );

        check(batches.size() == 3, "Incorrect number of batches");
        check(batches[0].batch_size() == 2, "First batch size incorrect");
        check(batches[1].batch_size() == 2, "Second batch size incorrect");
        check(batches[2].batch_size() == 1, "Last batch size incorrect");

        for (const auto& batch : batches) {
            check(
                batch.input_ids.size() == batch.attention_mask.size(),
                "Input and mask batch dimensions differ"
            );

            check(
                batch.input_ids.size() == batch.sample_indices.size(),
                "Sample index count mismatch"
            );

            const size_t length = batch.sequence_length();

            for (size_t i = 0; i < batch.batch_size(); ++i) {
                check(
                    batch.input_ids[i].size() == length,
                    "Input sequences are not padded equally"
                );

                check(
                    batch.attention_mask[i].size() == length,
                    "Attention mask length mismatch"
                );

                const auto& original =
                    tokenized.at(batch.sample_indices[i]);

                for (size_t j = 0; j < length; ++j) {
                    if (j < original.size()) {
                        check(
                            batch.input_ids[i][j] == original[j],
                            "Original token was modified"
                        );

                        check(
                            batch.attention_mask[i][j] == 1,
                            "Original token mask should be one"
                        );
                    } else {
                        check(
                            batch.input_ids[i][j] == config.pad_token_id,
                            "Incorrect padding token"
                        );

                        check(
                            batch.attention_mask[i][j] == 0,
                            "Padding mask should be zero"
                        );
                    }
                }
            }
        }

        BatchGeneratorConfig drop_config = config;
        drop_config.drop_last = true;

        std::vector<TrainingBatch> dropped_batches;

        check(
            generator.generate(
                tokenized,
                drop_config,
                dropped_batches,
                &error
            ),
            "Drop-last generation failed"
        );

        check(
            dropped_batches.size() == 2,
            "Drop-last should produce two batches"
        );

        check(
            dropped_batches[0].batch_size() == 2 &&
            dropped_batches[1].batch_size() == 2,
            "Drop-last batch sizes incorrect"
        );

        BatchGeneratorConfig shuffle_config = config;
        shuffle_config.shuffle = true;
        shuffle_config.seed = 1234;

        std::vector<TrainingBatch> shuffled_a;
        std::vector<TrainingBatch> shuffled_b;

        check(
            generator.generate(
                tokenized,
                shuffle_config,
                shuffled_a,
                &error
            ),
            "First shuffle failed"
        );

        check(
            generator.generate(
                tokenized,
                shuffle_config,
                shuffled_b,
                &error
            ),
            "Second shuffle failed"
        );

        check(
            shuffled_a.size() == shuffled_b.size(),
            "Deterministic shuffle batch count mismatch"
        );

        for (size_t i = 0; i < shuffled_a.size(); ++i) {
            check(
                shuffled_a[i].sample_indices ==
                    shuffled_b[i].sample_indices,
                "Shuffle with same seed is not deterministic"
            );
        }

        BatchGeneratorConfig invalid_config = config;
        invalid_config.batch_size = 0;

        const size_t previous_size = batches.size();

        check(
            !generator.generate(
                tokenized,
                invalid_config,
                batches,
                &error
            ),
            "Zero batch size should fail"
        );

        check(
            batches.size() == previous_size,
            "Failed generation modified existing batches"
        );

        std::cout << "Batch generation: PASS\n";
        std::cout << "Padding: PASS\n";
        std::cout << "Attention mask: PASS\n";
        std::cout << "Sample boundaries: PASS\n";
        std::cout << "Drop last: PASS\n";
        std::cout << "Deterministic shuffle: PASS\n";
        std::cout << "Input validation: PASS\n";
        std::cout << "All Batch Generator tests passed.\n";

        return 0;

    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

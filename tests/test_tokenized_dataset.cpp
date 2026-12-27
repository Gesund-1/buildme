#include "tokenized_dataset.h"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace nm::data;

        const std::string source = "build/tokenized_source.txt";

        {
            std::ofstream file(source);
            file << "halo dunia\n";
            file << "nano mind\n";
            file << "belajar Indonesia\n";
        }

        Dataset dataset;
        std::string error;

        check(
            dataset.load(source, DatasetConfig(), &error),
            "Dataset loading failed"
        );

        TokenizerTrainingConfig training_config;
        training_config.vocabulary.enable_byte_fallback = true;

        TokenizerTrainer trainer;

        check(
            trainer.train(dataset, training_config, &error),
            "Tokenizer training failed"
        );

        TokenizedDataset encoded;
        TokenizationConfig config;

        check(
            encoded.tokenize(dataset, trainer, config, &error),
            "Dataset tokenization failed"
        );

        check(encoded.size() == 3, "Sample count incorrect");
        check(encoded.total_tokens() > 0, "Token count is zero");

        check(
            encoded.at(0).front() == trainer.tokenizer().bos_id(),
            "BOS token missing"
        );

        check(
            encoded.at(0).back() == trainer.tokenizer().eos_id(),
            "EOS token missing"
        );

        check(
            trainer.decode(encoded.at(0)) == "halo dunia",
            "First sample decoding failed"
        );

        check(
            trainer.decode(encoded.at(1)) == "nano mind",
            "Second sample decoding failed"
        );

        check(
            trainer.decode(encoded.at(2)) == "belajar Indonesia",
            "Third sample decoding failed"
        );

        TokenizationConfig limited;
        limited.max_samples = 2;

        TokenizedDataset limited_dataset;

        check(
            limited_dataset.tokenize(
                dataset,
                trainer,
                limited,
                &error
            ),
            "Limited tokenization failed"
        );

        check(
            limited_dataset.size() == 2,
            "Maximum sample limit failed"
        );

        TokenizationConfig no_special;
        no_special.add_bos = false;
        no_special.add_eos = false;

        TokenizedDataset plain_dataset;

        check(
            plain_dataset.tokenize(
                dataset,
                trainer,
                no_special,
                &error
            ),
            "Tokenization without special tokens failed"
        );

        check(
            plain_dataset.at(0).front() != trainer.tokenizer().bos_id(),
            "Unexpected BOS token"
        );

        TokenizationConfig short_config;
        short_config.max_tokens_per_sample = 2;

        TokenizedDataset short_dataset;

        check(
            short_dataset.tokenize(
                dataset,
                trainer,
                short_config,
                &error
            ),
            "Limited token length failed"
        );

        for (const auto& sample : short_dataset.samples()) {
            check(
                sample.size() <= 2,
                "Maximum tokens per sample failed"
            );
        }

        const std::string output = "build/tokenized_test.nmd";

        check(
            encoded.save(output, &error),
            "Tokenized dataset save failed"
        );

        // Verify new header and legacy NanoMind dataset compatibility.
        {
            std::ifstream input(output);
            std::string header;
            std::getline(input, header);

            check(
                header == "GEMIND_TOKENIZED_1",
                "New GeMind tokenized dataset header"
            );

            std::ifstream source(output);
            std::string ignored;
            std::getline(source, ignored);

            const std::string legacy_path =
                "build/tokenized_legacy_test.nmd";

            std::ofstream legacy(legacy_path);
            legacy << "NANOMIND_TOKENIZED_1\n" << source.rdbuf();
            legacy.close();

            TokenizedDataset legacy_loaded;
            check(
                legacy_loaded.load(
                    legacy_path,
                    trainer.vocabulary_size(),
                    &error
                ),
                "Legacy NanoMind tokenized dataset load"
            );

            check(
                legacy_loaded.size() == encoded.size(),
                "Legacy dataset sample count preserved"
            );

            if (legacy_loaded.size() == encoded.size()) {
                bool same = true;
                for (size_t i = 0; i < encoded.size(); ++i) {
                    if (legacy_loaded.at(i) != encoded.at(i)) {
                        same = false;
                        break;
                    }
                }
                check(same, "Legacy dataset token IDs preserved");
            }

            std::remove(legacy_path.c_str());
        }

        TokenizedDataset loaded;

        check(
            loaded.load(output, trainer.vocabulary_size(), &error),
            "Tokenized dataset load failed"
        );

        check(
            loaded.size() == encoded.size(),
            "Loaded sample count mismatch"
        );

        check(
            loaded.total_tokens() == encoded.total_tokens(),
            "Loaded token count mismatch"
        );

        for (size_t i = 0; i < encoded.size(); ++i) {
            check(
                loaded.at(i) == encoded.at(i),
                "Loaded token IDs mismatch"
            );
        }

        TokenizedDataset transactional;

        check(
            transactional.tokenize(dataset, trainer, config, &error),
            "Initial transactional tokenization failed"
        );

        const size_t previous_size = transactional.size();

        check(
            !transactional.load(
                "build/nonexistent_tokenized_file.nmd",
                trainer.vocabulary_size(),
                &error
            ),
            "Missing file should fail"
        );

        check(
            transactional.size() == previous_size,
            "Failed load modified existing dataset"
        );

        TokenizedDataset empty;

        check(
            !empty.save("build/empty_tokenized.nmd", &error),
            "Saving empty dataset should fail"
        );

        std::cout << "Dataset tokenization: PASS\n";
        std::cout << "BOS/EOS handling: PASS\n";
        std::cout << "Sample boundary preservation: PASS\n";
        std::cout << "Maximum sample limit: PASS\n";
        std::cout << "Maximum token limit: PASS\n";
        std::cout << "Save/load: PASS\n";
        std::cout << "Transactional loading: PASS\n";
        std::cout << "Empty dataset validation: PASS\n";
        std::cout << "All Tokenized Dataset tests passed.\n";

        return 0;

    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

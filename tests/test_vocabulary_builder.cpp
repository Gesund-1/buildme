#include "vocabulary_builder.h"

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
        using namespace nm;
        using namespace nm::data;

        const std::string path = "build/vocabulary_test.txt";

        {
            std::ofstream file(path);
            file << "halo dunia halo\n";
            file << "nano dunia halo\n";
            file << "belajar nano\n";
        }

        Dataset dataset;
        DatasetConfig dataset_config;

        std::string error;

        check(
            dataset.load(path, dataset_config, &error),
            "Dataset loading failed"
        );

        VocabularyConfig config;
        config.min_frequency = 1;
        config.max_vocabulary_size = 10;
        config.enable_byte_fallback = false;

        VocabularyBuilder builder(config);
        Tokenizer tokenizer;

        check(
            builder.build(dataset, tokenizer, &error),
            "Vocabulary building failed"
        );

        check(
            builder.unique_tokens() == 4,
            "Unexpected vocabulary entry count"
        );

        check(
            builder.entries()[0].token == "halo" &&
            builder.entries()[0].frequency == 3,
            "Frequency sorting failed"
        );

        check(
            builder.entries()[1].token == "dunia" &&
            builder.entries()[1].frequency == 2,
            "Second frequency sorting failed"
        );

        check(
            tokenizer.contains("halo") &&
            tokenizer.contains("dunia") &&
            tokenizer.contains("nano"),
            "Tokenizer integration failed"
        );

        check(
            builder.added_tokens() == 4,
            "Added token count incorrect"
        );

        VocabularyConfig limited_config;
        limited_config.max_vocabulary_size = 2;
        limited_config.enable_byte_fallback = false;

        VocabularyBuilder limited_builder(limited_config);
        Tokenizer limited_tokenizer;

        check(
            limited_builder.build(
                dataset,
                limited_tokenizer,
                &error
            ),
            "Limited vocabulary build failed"
        );

        check(
            limited_tokenizer.vocab_size() == 2,
            "Maximum vocabulary limit failed"
        );

        VocabularyConfig minimum_config;
        minimum_config.min_frequency = 2;
        minimum_config.enable_byte_fallback = false;

        VocabularyBuilder minimum_builder(minimum_config);
        Tokenizer minimum_tokenizer;

        check(
            minimum_builder.build(
                dataset,
                minimum_tokenizer,
                &error
            ),
            "Minimum frequency build failed"
        );

        check(
            minimum_builder.unique_tokens() == 3,
            "Minimum frequency filtering failed"
        );

        check(
            minimum_tokenizer.contains("halo") &&
            minimum_tokenizer.contains("dunia") &&
            !minimum_tokenizer.contains("belajar"),
            "Minimum frequency result incorrect"
        );

        VocabularyConfig byte_config;
        byte_config.enable_byte_fallback = true;

        VocabularyBuilder byte_builder(byte_config);
        Tokenizer byte_tokenizer;

        check(
            byte_builder.build(
                dataset,
                byte_tokenizer,
                &error
            ),
            "Byte fallback build failed"
        );

        check(
            byte_tokenizer.encode("未知").size() > 0,
            "Byte fallback encoding failed"
        );

        const std::string vocab_path = "build/vocabulary_test.nmv";

        check(
            byte_tokenizer.save(vocab_path),
            "Vocabulary save failed"
        );

        Tokenizer loaded;
        check(
            loaded.load(vocab_path),
            "Vocabulary reload failed"
        );

        check(
            loaded.encode("halo dunia") ==
                byte_tokenizer.encode("halo dunia"),
            "Saved vocabulary mismatch"
        );

        Dataset empty_dataset;
        VocabularyBuilder empty_builder;
        Tokenizer empty_tokenizer;

        check(
            !empty_builder.build(
                empty_dataset,
                empty_tokenizer,
                &error
            ),
            "Empty dataset should fail"
        );

        std::cout << "Frequency counting: PASS\n";
        std::cout << "Frequency sorting: PASS\n";
        std::cout << "Minimum frequency: PASS\n";
        std::cout << "Maximum vocabulary: PASS\n";
        std::cout << "Tokenizer integration: PASS\n";
        std::cout << "Byte fallback: PASS\n";
        std::cout << "Vocabulary save/load: PASS\n";
        std::cout << "Empty dataset validation: PASS\n";
        std::cout << "All Vocabulary Builder tests passed.\n";

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

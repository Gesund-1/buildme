#include "tokenizer_training.h"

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

        const std::string dataset_path =
            "build/tokenizer_training_test.txt";

        {
            std::ofstream file(dataset_path);
            file << "halo dunia halo\n";
            file << "belajar NanoMind\n";
            file << "dunia Indonesia\n";
        }

        Dataset dataset;
        std::string error;

        check(
            dataset.load(dataset_path, DatasetConfig(), &error),
            "Dataset loading failed"
        );

        TokenizerTrainingConfig config;
        config.vocabulary.enable_byte_fallback = true;
        config.vocabulary.min_frequency = 1;
        config.vocabulary.max_vocabulary_size = 100;

        TokenizerTrainer trainer;

        check(
            trainer.train(dataset, config, &error),
            "Tokenizer training failed"
        );

        check(trainer.trained(), "Training state incorrect");

        check(
            trainer.tokenizer().bos_id() >= 0,
            "BOS token missing"
        );

        check(
            trainer.tokenizer().eos_id() >= 0,
            "EOS token missing"
        );

        check(
            trainer.tokenizer().unk_id() >= 0,
            "UNK token missing"
        );

        check(
            trainer.tokenizer().contains("halo"),
            "Dataset vocabulary missing"
        );

        std::vector<int> encoded =
            trainer.encode("  halo dunia  ", true, true);

        check(encoded.size() >= 3, "Encoded sequence too short");

        check(
            encoded.front() == trainer.tokenizer().bos_id(),
            "BOS insertion failed"
        );

        check(
            encoded.back() == trainer.tokenizer().eos_id(),
            "EOS insertion failed"
        );

        std::string decoded = trainer.decode(encoded);

        check(
            decoded == "halo dunia",
            "Encode/decode preprocessing mismatch"
        );

        std::string unicode = "Indonesia";
        unicode += " ";
        unicode += "\xC3\xA9";
        unicode += " ";
        unicode += "\xE2\x9C\x93";

        std::vector<int> unicode_ids = trainer.encode(unicode);

        check(
            trainer.decode(unicode_ids) == unicode,
            "UTF-8 round trip failed"
        );

        const std::string vocab_path =
            "build/tokenizer_training_test.nmv";

        check(
            trainer.save(vocab_path),
            "Tokenizer save failed"
        );

        TokenizerTrainer loaded;

        check(
            loaded.load(vocab_path),
            "Tokenizer load failed"
        );

        check(
            loaded.trained(),
            "Loaded training state incorrect"
        );

        check(
            loaded.tokenizer().bos_id() ==
                trainer.tokenizer().bos_id(),
            "Loaded BOS ID mismatch"
        );

        check(
            loaded.tokenizer().eos_id() ==
                trainer.tokenizer().eos_id(),
            "Loaded EOS ID mismatch"
        );

        check(
            loaded.tokenizer().vocab_size() ==
                trainer.tokenizer().vocab_size(),
            "Loaded vocabulary size mismatch"
        );

        check(
            loaded.decode(
                loaded.tokenizer().encode("halo dunia")
            ) == "halo dunia",
            "Loaded tokenizer encoding failed"
        );

        TokenizerTrainer empty_trainer;

        check(
            !empty_trainer.train(
                Dataset(),
                config,
                &error
            ),
            "Empty dataset should fail"
        );

        check(
            !empty_trainer.save("build/invalid.nmv"),
            "Untrained tokenizer should not save"
        );

        std::cout << "Dataset integration: PASS\n";
        std::cout << "Text preprocessing integration: PASS\n";
        std::cout << "Vocabulary integration: PASS\n";
        std::cout << "BOS/EOS/UNK setup: PASS\n";
        std::cout << "Encode/decode: PASS\n";
        std::cout << "UTF-8 byte fallback: PASS\n";
        std::cout << "Tokenizer save/load: PASS\n";
        std::cout << "Invalid training validation: PASS\n";
        std::cout << "All Tokenizer Training tests passed.\n";

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

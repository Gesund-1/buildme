#include "dataset_stream.h"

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

        std::string error;

        {
            std::ofstream file("build/stream_source.txt");
            file << "halo dunia\n";
            file << "\n";
            file << "nano mind\n";
            file << "belajar AI lokal\n";
        }

        DatasetStream stream;
        DatasetConfig config;
        config.format = DatasetFormat::TXT;
        config.skip_empty_lines = true;

        check(
            stream.open("build/stream_source.txt", config, &error),
            "TXT stream open failed"
        );

        std::string sample;
        bool has_sample = false;
        std::vector<std::string> text_samples;

        while (true) {
            check(
                stream.next(sample, has_sample, &error),
                "TXT stream read failed"
            );

            if (!has_sample) break;
            text_samples.push_back(sample);
        }

        check(text_samples.size() == 3, "TXT sample count incorrect");
        check(text_samples[0] == "halo dunia", "TXT sample 1 incorrect");
        check(text_samples[1] == "nano mind", "TXT sample 2 incorrect");
        check(text_samples[2] == "belajar AI lokal", "TXT sample 3 incorrect");
        check(stream.samples_read() == 3, "TXT read counter incorrect");

        stream.close();

        {
            std::ofstream file("build/stream_source.jsonl");
            file << "{\"text\":\"halo dunia\",\"id\":1}\n";
            file << "{\"id\":2,\"text\":\"belajar \\u0041I\"}\n";
            file << "{\"metadata\":{\"source\":\"local\"},\"text\":\"nano mind\"}\n";
            file << "{\"text\":\"Indonesia \\uD83D\\uDE80\"}\n";
        }

        DatasetConfig json_config;
        json_config.format = DatasetFormat::JSONL;
        json_config.text_field = "text";

        check(
            stream.open(
                "build/stream_source.jsonl",
                json_config,
                &error
            ),
            "JSONL stream open failed"
        );

        std::vector<std::string> json_samples;

        while (true) {
            check(
                stream.next(sample, has_sample, &error),
                "JSONL stream read failed"
            );

            if (!has_sample) break;
            json_samples.push_back(sample);
        }

        check(json_samples.size() == 4, "JSONL sample count incorrect");
        check(json_samples[0] == "halo dunia", "JSONL sample 1 incorrect");
        check(json_samples[1] == "belajar AI", "JSONL Unicode escape failed");
        check(json_samples[2] == "nano mind", "JSONL nested field failed");

        check(
            json_samples[3] == "Indonesia \xF0\x9F\x9A\x80",
            "JSONL surrogate pair failed"
        );

        stream.close();

        Dataset training_dataset;
        DatasetConfig training_data_config;
        training_data_config.format = DatasetFormat::TXT;

        check(
            training_dataset.load(
                "build/stream_source.txt",
                training_data_config,
                &error
            ),
            "Training dataset load failed"
        );

        TokenizerTrainingConfig training_config;
        training_config.vocabulary.enable_byte_fallback = true;

        TokenizerTrainer trainer;

        check(
            trainer.train(
                training_dataset,
                training_config,
                &error
            ),
            "Tokenizer training failed"
        );

        check(
            stream.open(
                "build/stream_source.txt",
                training_data_config,
                &error
            ),
            "Pipeline stream open failed"
        );

        StreamingTokenizationPipeline pipeline;
        StreamingTokenizationResult stats;
        std::vector<std::vector<int>> encoded;

        check(
            pipeline.run(
                stream,
                trainer,
                encoded,
                &stats,
                &error
            ),
            "Streaming tokenization failed"
        );

        check(stats.samples_processed == 3, "Pipeline sample count incorrect");
        check(stats.tokens_processed > 0, "Pipeline token count is zero");
        check(encoded.size() == 3, "Pipeline output size incorrect");

        size_t actual_tokens = 0;

        for (const auto& ids : encoded) {
            actual_tokens += ids.size();
        }

        check(
            actual_tokens == stats.tokens_processed,
            "Pipeline token statistics mismatch"
        );

        check(
            trainer.decode(encoded[0]) == "halo dunia",
            "Pipeline first sample decoding failed"
        );

        stream.close();

        DatasetConfig limited_config;
        limited_config.format = DatasetFormat::TXT;
        limited_config.max_samples = 2;

        check(
            stream.open(
                "build/stream_source.txt",
                limited_config,
                &error
            ),
            "Limited stream open failed"
        );

        size_t limited_count = 0;

        while (true) {
            check(
                stream.next(sample, has_sample, &error),
                "Limited stream read failed"
            );

            if (!has_sample) break;
            ++limited_count;
        }

        check(limited_count == 2, "Stream maximum sample limit failed");

        stream.close();

        {
            std::ofstream file("build/stream_invalid.jsonl");
            file << "{\"id\":1}\n";
        }

        check(
            stream.open(
                "build/stream_invalid.jsonl",
                json_config,
                &error
            ),
            "Invalid JSONL stream open failed"
        );

        check(
            !stream.next(sample, has_sample, &error),
            "Missing text field should fail"
        );

        stream.close();

        DatasetStream missing_stream;

        check(
            !missing_stream.open(
                "build/stream_missing.txt",
                DatasetConfig(),
                &error
            ),
            "Missing file should fail"
        );

        std::cout << "TXT streaming: PASS\n";
        std::cout << "JSONL streaming: PASS\n";
        std::cout << "Unicode and surrogate pairs: PASS\n";
        std::cout << "Nested JSON fields: PASS\n";
        std::cout << "Streaming tokenization: PASS\n";
        std::cout << "Token statistics: PASS\n";
        std::cout << "Maximum sample limit: PASS\n";
        std::cout << "Invalid JSONL validation: PASS\n";
        std::cout << "Missing file validation: PASS\n";
        std::cout << "All Dataset Stream tests passed.\n";

        return 0;

    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

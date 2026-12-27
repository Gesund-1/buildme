#include "dataset.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace nm::data;

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void write_file(
    const std::string& path,
    const std::string& content
) {
    std::ofstream file(path, std::ios::binary);

    if (!file) {
        throw std::runtime_error("Cannot create test file");
    }

    file << content;
}

int main() {
    try {
        Dataset dataset;
        DatasetConfig config;
        std::string error;

        // TXT
        write_file(
            "build/test_dataset.txt",
            "Halo Indonesia\n\n"
            "NanoMind Engine\n"
            "Belajar AI\n"
        );

        config.format = DatasetFormat::TXT;

        check(
            dataset.load("build/test_dataset.txt", config, &error),
            "TXT loading failed"
        );

        check(dataset.size() == 3, "TXT sample count incorrect");
        check(dataset.at(0) == "Halo Indonesia", "TXT first sample incorrect");
        check(dataset.at(1) == "NanoMind Engine", "TXT second sample incorrect");

        std::cout << "[PASS] TXT loading\n";

        // JSONL
        write_file(
            "build/test_dataset.jsonl",
            "{\"text\":\"Halo Indonesia\"}\n"
            "{\"text\":\"NanoMind Engine\"}\n"
            "{\"text\":\"Belajar AI\"}\n"
        );

        config.format = DatasetFormat::JSONL;

        check(
            dataset.load("build/test_dataset.jsonl", config, &error),
            "JSONL loading failed"
        );

        check(dataset.size() == 3, "JSONL sample count incorrect");
        check(dataset.at(0) == "Halo Indonesia", "JSONL first sample incorrect");

        std::cout << "[PASS] JSONL loading\n";

        // JSON escape and Unicode
        write_file(
            "build/test_dataset_unicode.jsonl",
            "{\"text\":\"Baris satu\\nBaris dua\"}\n"
            "{\"text\":\"\\u0048\\u0061\\u006c\\u006f\"}\n"
            "{\"text\":\"\\uD83D\\uDE00\"}\n"
        );

        check(
            dataset.load(
                "build/test_dataset_unicode.jsonl",
                config,
                &error
            ),
            "JSON Unicode loading failed"
        );

        check(
            dataset.at(0) == "Baris satu\nBaris dua",
            "JSON newline escape incorrect"
        );

        check(
            dataset.at(1) == "Halo",
            "JSON Unicode escape incorrect"
        );

        check(
            dataset.at(2).size() == 4,
            "JSON surrogate pair incorrect"
        );

        std::cout << "[PASS] JSON escapes and Unicode\n";

        // Custom field
        write_file(
            "build/test_dataset_custom.jsonl",
            "{\"content\":\"Custom field data\"}\n"
        );

        config.text_field = "content";

        check(
            dataset.load(
                "build/test_dataset_custom.jsonl",
                config,
                &error
            ),
            "Custom JSON field failed"
        );

        check(
            dataset.at(0) == "Custom field data",
            "Custom JSON field incorrect"
        );

        std::cout << "[PASS] Custom JSON field\n";

        // Maximum samples
        config.text_field = "text";
        config.max_samples = 2;

        check(
            dataset.load(
                "build/test_dataset.jsonl",
                config,
                &error
            ),
            "Maximum samples loading failed"
        );

        check(dataset.size() == 2, "Maximum sample limit incorrect");

        std::cout << "[PASS] Maximum sample limit\n";

        // Invalid JSON must not replace existing dataset
        write_file(
            "build/test_dataset_invalid.jsonl",
            "{\"text\":\"Valid\"}\n"
            "{\"text\":invalid}\n"
        );

        config.max_samples = 0;

        check(
            !dataset.load(
                "build/test_dataset_invalid.jsonl",
                config,
                &error
            ),
            "Invalid JSON was accepted"
        );

        check(dataset.size() == 2, "Dataset changed after failed loading");
        check(!error.empty(), "Missing error message");

        std::cout << "[PASS] Invalid JSON rejection\n";
        std::cout << "[PASS] Dataset preserved after failure\n";

        // Missing file
        check(
            !dataset.load("build/nonexistent_dataset.txt", config, &error),
            "Missing file was accepted"
        );

        std::cout << "[PASS] Missing file rejection\n";

        std::remove("build/test_dataset.txt");
        std::remove("build/test_dataset.jsonl");
        std::remove("build/test_dataset_unicode.jsonl");
        std::remove("build/test_dataset_custom.jsonl");
        std::remove("build/test_dataset_invalid.jsonl");

        std::cout << "All Dataset tests passed.\n";

    } catch (const std::exception& exception) {
        std::cerr << "TEST FAILED: "
                  << exception.what() << '\n';
        return 1;
    }

    return 0;
}

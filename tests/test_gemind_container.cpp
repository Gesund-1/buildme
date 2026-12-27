#include "gemind_container.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

void test_round_trip() {
    GemindContainer original;
    std::string error;

    const std::vector<uint8_t> model = {
        1, 2, 3, 4, 5, 6, 7, 8
    };

    const std::vector<uint8_t> tokenizer = {
        71, 69, 77, 73, 78, 68
    };

    bool a = original.add_section("MODEL", model, 1, &error);
    bool b = original.add_section("TOKENIZER", tokenizer, 2, &error);

    check(a && b, "Add model and tokenizer sections");

    bool saved = original.save("test_gemind_container.tmp", &error);
    check(saved, "Save container");

    GemindContainer loaded;
    bool opened = loaded.load("test_gemind_container.tmp", &error);
    check(opened, "Load container");

    if (opened) {
        std::vector<uint8_t> restored;

        bool model_ok = loaded.get_section("MODEL", restored);
        check(model_ok && restored == model, "Model section round trip");

        bool tokenizer_ok = loaded.get_section("TOKENIZER", restored);
        check(
            tokenizer_ok && restored == tokenizer,
            "Tokenizer section round trip"
        );

        check(
            loaded.sections().size() == 2,
            "Section count preserved"
        );
    }

    std::remove("test_gemind_container.tmp");
}

void test_duplicate_section() {
    GemindContainer container;
    std::string error;

    bool first = container.add_section("MODEL", {1, 2, 3}, 0, &error);
    bool second = container.add_section("MODEL", {4, 5}, 0, &error);

    check(first, "First section accepted");
    check(!second, "Duplicate section rejected");
}

void test_invalid_name() {
    GemindContainer container;
    std::string error;

    check(
        !container.add_section("../MODEL", {1}, 0, &error),
        "Path traversal section name rejected"
    );

    check(
        !container.add_section("", {1}, 0, &error),
        "Empty section name rejected"
    );
}

void test_checksum_detection() {
    GemindContainer container;
    std::string error;

    container.add_section("MODEL", {10, 20, 30, 40}, 0, &error);

    bool saved = container.save("test_gemind_corrupt.tmp", &error);
    check(saved, "Create checksum test file");

    if (saved) {
        std::fstream file(
            "test_gemind_corrupt.tmp",
            std::ios::binary | std::ios::in | std::ios::out
        );

        file.seekp(-1, std::ios::end);
        char value = 99;
        file.write(&value, 1);
        file.close();

        GemindContainer loaded;
        check(
            !loaded.load("test_gemind_corrupt.tmp", &error),
            "Corrupted section rejected"
        );
    }

    std::remove("test_gemind_corrupt.tmp");
}

void test_truncated_file() {
    {
        std::ofstream file(
            "test_gemind_truncated.tmp",
            std::ios::binary
        );
        file.write("GEMFILE1", 8);
    }

    GemindContainer loaded;
    std::string error;

    check(
        !loaded.load("test_gemind_truncated.tmp", &error),
        "Truncated container rejected"
    );

    std::remove("test_gemind_truncated.tmp");
}

int main() {
    std::cout << "GeMind Container Tests\n";

    test_round_trip();
    test_duplicate_section();
    test_invalid_name();
    test_checksum_detection();
    test_truncated_file();

    std::cout << "\nPassed: " << passed
              << "\nFailed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

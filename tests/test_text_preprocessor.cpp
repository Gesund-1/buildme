#include "text_preprocessor.h"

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

        TextPreprocessor processor;

        check(
            processor.process("  Halo dunia  ") == "Halo dunia",
            "Whitespace trimming failed"
        );

        check(
            processor.process("Baris 1\r\nBaris 2\rBaris 3") ==
                "Baris 1\nBaris 2\nBaris 3",
            "Newline normalization failed"
        );

        check(
            processor.process("Halo Indonesia") == "Halo Indonesia",
            "Normal text changed unexpectedly"
        );

        const std::string unicode =
            "Selamat pagi, Indonesia! "
            "Belajar bahasa Indonesia.";

        check(
            processor.process(unicode) == unicode,
            "UTF-8 text was modified"
        );

        TextPreprocessorConfig collapse_config;
        collapse_config.collapse_whitespace = true;

        TextPreprocessor collapse_processor(collapse_config);

        check(
            collapse_processor.process(
                "  Halo   dunia \n\tNanoMind  "
            ) == "Halo dunia NanoMind",
            "Whitespace collapsing failed"
        );

        TextPreprocessorConfig control_config;
        control_config.remove_control_chars = true;

        TextPreprocessor control_processor(control_config);

        std::string control_input = "Halo";
        control_input.push_back('\x01');
        control_input += "Dunia";
        control_input.push_back('\x7F');

        check(
            control_processor.process(control_input) == "HaloDunia",
            "Control character removal failed"
        );

        std::string unicode_input = "Indonesia: ";
        unicode_input += "\xC3\xA9";
        unicode_input += " ";
        unicode_input += "\xE2\x9C\x93";

        check(
            control_processor.process(unicode_input) == unicode_input,
            "Unicode preservation failed"
        );

        TextPreprocessorConfig preserve_config;
        preserve_config.normalize_newlines = false;
        preserve_config.trim_whitespace = false;

        TextPreprocessor preserve_processor(preserve_config);

        const std::string unchanged = "  A\r\nB  ";

        check(
            preserve_processor.process(unchanged) == unchanged,
            "Disabled preprocessing options were ignored"
        );

        check(
            processor.config().normalize_newlines,
            "Configuration getter failed"
        );

        std::cout << "Whitespace trimming: PASS\n";
        std::cout << "Newline normalization: PASS\n";
        std::cout << "Whitespace collapsing: PASS\n";
        std::cout << "Control character removal: PASS\n";
        std::cout << "UTF-8 preservation: PASS\n";
        std::cout << "Configuration options: PASS\n";
        std::cout << "All Text Preprocessor tests passed.\n";

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}

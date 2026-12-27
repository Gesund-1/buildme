#include "cli_commands.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace nm;
using namespace nm::cli;

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_temperature() {
    GenerationOptions options;

    check(
        handle_setting_command("/temp 0.5", options, 100),
        "Temperature command handled"
    );

    check(
        std::fabs(options.temperature - 0.5f) < 0.0001f,
        "Temperature updated"
    );
}

void test_top_k() {
    GenerationOptions options;

    check(
        handle_setting_command("/top_k 20", options, 100),
        "Top-K command handled"
    );

    check(options.top_k == 20, "Top-K updated");
}

void test_top_p() {
    GenerationOptions options;

    check(
        handle_setting_command("/top_p 0.8", options, 100),
        "Top-P command handled"
    );

    check(
        std::fabs(options.top_p - 0.8f) < 0.0001f,
        "Top-P updated"
    );
}

void test_max_tokens() {
    GenerationOptions options;

    check(
        handle_setting_command("/max_tokens 128", options, 100),
        "Max tokens command handled"
    );

    check(options.max_new_tokens == 128, "Max tokens updated");
}

void test_repetition_penalty() {
    GenerationOptions options;

    check(
        handle_setting_command(
            "/repetition_penalty 1.5",
            options,
            100
        ),
        "Repetition penalty command handled"
    );

    check(
        std::fabs(options.repetition_penalty - 1.5f) < 0.0001f,
        "Repetition penalty updated"
    );
}

void test_greedy_and_sampling() {
    GenerationOptions options;

    check(
        handle_setting_command("/greedy", options, 100),
        "Greedy command handled"
    );

    check(!options.do_sample, "Greedy mode enabled");

    check(
        handle_setting_command("/sample", options, 100),
        "Sampling command handled"
    );

    check(options.do_sample, "Sampling mode enabled");
}

void test_invalid_values_preserve_settings() {
    GenerationOptions options;
    const float original = options.temperature;

    check(
        handle_setting_command("/temp 200", options, 100),
        "Invalid temperature command handled"
    );

    check(
        options.temperature == original,
        "Invalid value does not change settings"
    );
}

void test_unknown_command() {
    GenerationOptions options;

    check(
        !handle_setting_command("/unknown", options, 100),
        "Unknown command is not handled"
    );
}

void test_missing_argument() {
    GenerationOptions options;

    check(
        handle_setting_command("/temp", options, 100),
        "Missing argument command handled"
    );

    check(
        std::fabs(options.temperature - 0.8f) < 0.0001f,
        "Missing argument preserves temperature"
    );
}

int main() {
    try {
        test_temperature();
        test_top_k();
        test_top_p();
        test_max_tokens();
        test_repetition_penalty();
        test_greedy_and_sampling();
        test_invalid_values_preserve_settings();
        test_unknown_command();
        test_missing_argument();

        std::cout << "All CLI command tests passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "CLI test failed: " << e.what() << '\n';
        return 1;
    }
}

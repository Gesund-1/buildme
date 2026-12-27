#include "cli_commands.h"

#include <cmath>
#include <limits>
#include <sstream>
#include <iostream>

namespace nm {
namespace cli {

namespace {

bool parse_number(const std::string& text, double& value) {
    std::istringstream stream(text);
    stream >> value;

    if (!stream || !stream.eof() || !std::isfinite(value)) {
        return false;
    }

    return true;
}

}

void print_help() {
    std::cout
        << "\nGeMind CLI Commands\n"
        << "  /help              Show this help\n"
        << "  /settings          Show generation settings\n"
        << "  /temp <value>      Set temperature\n"
        << "  /top_k <value>     Set Top-K\n"
        << "  /top_p <value>     Set Top-P\n"
        << "  /repetition_penalty <value>  Set repetition penalty\n"
        << "  /max_tokens <n>    Set maximum new tokens\n"
        << "  /greedy            Use greedy decoding\n"
        << "  /sample            Use sampling\n"
        << "  /reset             Clear conversation history\n"
        << "  /exit              Exit GeMind\n\n";
}

void print_settings(const GenerationOptions& options) {
    std::cout
        << "\nGeneration Settings\n"
        << "  max_new_tokens: " << options.max_new_tokens << '\n'
        << "  temperature: " << options.temperature << '\n'
        << "  top_k: " << options.top_k << '\n'
        << "  top_p: " << options.top_p << '\n'
        << "  repetition_penalty: "
        << options.repetition_penalty << '\n'
        << "  decoding: "
        << (options.do_sample && options.temperature > 0.0f
            ? "sampling"
            : "greedy")
        << "\n\n";
}

bool handle_setting_command(
    const std::string& command,
    GenerationOptions& options,
    size_t vocab_size
) {
    std::istringstream input(command);
    std::string name;
    std::string argument;
    std::string extra;

    input >> name;

    if (name == "/settings" ||
        name == "/greedy" ||
        name == "/sample") {

        if (input >> extra) {
            std::cout << "Usage: " << name << '\n';
            return true;
        }

        if (name == "/settings") {
            print_settings(options);
        } else if (name == "/greedy") {
            options.do_sample = false;
            std::cout << "Decoding mode: greedy\n";
        } else {
            options.do_sample = true;
            std::cout << "Decoding mode: sampling\n";
        }

        return true;
    }

    if (name != "/temp" &&
        name != "/top_k" &&
        name != "/top_p" &&
        name != "/max_tokens" &&
        name != "/repetition_penalty") {
        return false;
    }

    if (!(input >> argument) || (input >> extra)) {
        std::cout << "Usage: " << name << " <value>\n";
        return true;
    }

    double value = 0.0;

    if (!parse_number(argument, value)) {
        std::cout << "Invalid numeric value.\n";
        return true;
    }

    GenerationOptions candidate = options;

    if (name == "/temp") {
        if (value < 0.0 || value > 100.0) {
            std::cout << "Temperature must be between 0 and 100.\n";
            return true;
        }
        candidate.temperature = static_cast<float>(value);
    } else if (name == "/top_k") {
        if (value < 0.0 ||
            value > static_cast<double>(vocab_size) ||
            std::floor(value) != value) {
            std::cout << "Top-K must be an integer from 0 to "
                      << vocab_size << ".\n";
            return true;
        }
        candidate.top_k = static_cast<size_t>(value);
    } else if (name == "/top_p") {
        if (value <= 0.0 || value > 1.0) {
            std::cout << "Top-P must be in range (0, 1].\n";
            return true;
        }
        candidate.top_p = static_cast<float>(value);
    } else if (name == "/max_tokens") {
        if (value < 1.0 ||
            value > static_cast<double>(
                std::numeric_limits<size_t>::max()
            ) ||
            std::floor(value) != value) {
            std::cout << "max_tokens must be a positive integer.\n";
            return true;
        }
        candidate.max_new_tokens = static_cast<size_t>(value);
    } else if (name == "/repetition_penalty") {
        if (value < 1.0 || value > 10.0) {
            std::cout << "Repetition penalty must be between 1 and 10.\n";
            return true;
        }
        candidate.repetition_penalty = static_cast<float>(value);
    }

    std::string error;

    if (!Generation::validate_options(candidate, &error)) {
        std::cout << "Invalid setting: " << error << '\n';
        return true;
    }

    options = candidate;
    std::cout << name << " updated successfully.\n";
    return true;
}

}
}

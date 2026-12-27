#include "text_preprocessor.h"

namespace nm {
namespace data {

namespace {

bool is_ascii_whitespace(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' ||
           c == '\r' || c == '\f' || c == '\v';
}

bool is_ascii_control(unsigned char c) {
    return c < 32 || c == 127;
}

std::string normalize_newlines(const std::string& input) {
    std::string output;
    output.reserve(input.size());

    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\r') {
            output.push_back('\n');

            if (i + 1 < input.size() && input[i + 1] == '\n') {
                ++i;
            }
        } else {
            output.push_back(input[i]);
        }
    }

    return output;
}

std::string trim(const std::string& input) {
    size_t start = 0;
    size_t end = input.size();

    while (start < end &&
           is_ascii_whitespace(
               static_cast<unsigned char>(input[start]))) {
        ++start;
    }

    while (end > start &&
           is_ascii_whitespace(
               static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }

    return input.substr(start, end - start);
}

std::string collapse(const std::string& input) {
    std::string output;
    output.reserve(input.size());

    bool previous_whitespace = false;

    for (unsigned char c : input) {
        if (is_ascii_whitespace(c)) {
            if (!previous_whitespace) {
                output.push_back(' ');
            }

            previous_whitespace = true;
        } else {
            output.push_back(static_cast<char>(c));
            previous_whitespace = false;
        }
    }

    return output;
}

std::string remove_controls(const std::string& input) {
    std::string output;
    output.reserve(input.size());

    for (unsigned char c : input) {
        if (!is_ascii_control(c) || is_ascii_whitespace(c)) {
            output.push_back(static_cast<char>(c));
        }
    }

    return output;
}

}

TextPreprocessor::TextPreprocessor(
    const TextPreprocessorConfig& config
)
    : config_(config) {}

std::string TextPreprocessor::process(
    const std::string& text
) const {
    std::string output = text;

    if (config_.normalize_newlines) {
        output = normalize_newlines(output);
    }

    if (config_.remove_control_chars) {
        output = remove_controls(output);
    }

    if (config_.collapse_whitespace) {
        output = collapse(output);
    }

    if (config_.trim_whitespace) {
        output = trim(output);
    }

    return output;
}

const TextPreprocessorConfig& TextPreprocessor::config() const {
    return config_;
}

}
}

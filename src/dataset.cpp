#include "dataset.h"

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace nm {
namespace data {

namespace {

bool is_space(char c) {
    return c == ' ' || c == '\t' ||
           c == '\r' || c == '\n';
}

std::string trim(const std::string& value) {
    size_t start = 0;
    size_t end = value.size();

    while (start < end && is_space(value[start])) {
        ++start;
    }

    while (end > start && is_space(value[end - 1])) {
        --end;
    }

    return value.substr(start, end - start);
}

void append_utf8(std::string& output, uint32_t codepoint) {
    if (codepoint <= 0x7F) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        output.push_back(static_cast<char>(
            0xC0 | (codepoint >> 6)
        ));
        output.push_back(static_cast<char>(
            0x80 | (codepoint & 0x3F)
        ));
    } else if (codepoint <= 0xFFFF) {
        output.push_back(static_cast<char>(
            0xE0 | (codepoint >> 12)
        ));
        output.push_back(static_cast<char>(
            0x80 | ((codepoint >> 6) & 0x3F)
        ));
        output.push_back(static_cast<char>(
            0x80 | (codepoint & 0x3F)
        ));
    } else {
        output.push_back(static_cast<char>(
            0xF0 | (codepoint >> 18)
        ));
        output.push_back(static_cast<char>(
            0x80 | ((codepoint >> 12) & 0x3F)
        ));
        output.push_back(static_cast<char>(
            0x80 | ((codepoint >> 6) & 0x3F)
        ));
        output.push_back(static_cast<char>(
            0x80 | (codepoint & 0x3F)
        ));
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& input)
        : input_(input), position_(0) {}

    bool parse_text_field(
        const std::string& field,
        std::string& output
    ) {
        skip_whitespace();

        if (!consume('{')) {
            return false;
        }

        bool found = false;

        skip_whitespace();

        if (consume('}')) {
            skip_whitespace();
            return position_ == input_.size();
        }

        while (position_ < input_.size()) {
            std::string key;

            if (!parse_string(key)) {
                return false;
            }

            skip_whitespace();

            if (!consume(':')) {
                return false;
            }

            skip_whitespace();

            if (key == field) {
                if (found || position_ >= input_.size() ||
                    input_[position_] != '"') {
                    return false;
                }

                if (!parse_string(output)) {
                    return false;
                }

                found = true;
            } else {
                if (!skip_value(0)) {
                    return false;
                }
            }

            skip_whitespace();

            if (consume('}')) {
                break;
            }

            if (!consume(',')) {
                return false;
            }

            skip_whitespace();
        }

        skip_whitespace();

        return found && position_ == input_.size();
    }

private:
    const std::string& input_;
    size_t position_;

    void skip_whitespace() {
        while (position_ < input_.size() &&
               is_space(input_[position_])) {
            ++position_;
        }
    }

    bool consume(char expected) {
        if (position_ >= input_.size() ||
            input_[position_] != expected) {
            return false;
        }

        ++position_;
        return true;
    }

    int hex_digit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool parse_hex4(uint32_t& value) {
        if (input_.size() - position_ < 4) {
            return false;
        }

        value = 0;

        for (int i = 0; i < 4; ++i) {
            int digit = hex_digit(input_[position_++]);

            if (digit < 0) {
                return false;
            }

            value = (value << 4) |
                    static_cast<uint32_t>(digit);
        }

        return true;
    }

    bool parse_string(std::string& output) {
        if (!consume('"')) {
            return false;
        }

        output.clear();

        while (position_ < input_.size()) {
            unsigned char c =
                static_cast<unsigned char>(input_[position_++]);

            if (c == '"') {
                return true;
            }

            if (c < 0x20) {
                return false;
            }

            if (c != '\\') {
                output.push_back(static_cast<char>(c));
                continue;
            }

            if (position_ >= input_.size()) {
                return false;
            }

            char escaped = input_[position_++];

            switch (escaped) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;

                case 'u': {
                    uint32_t codepoint = 0;

                    if (!parse_hex4(codepoint)) {
                        return false;
                    }

                    if (codepoint >= 0xD800 &&
                        codepoint <= 0xDBFF) {
                        if (input_.size() - position_ < 6 ||
                            input_[position_] != '\\' ||
                            input_[position_ + 1] != 'u') {
                            return false;
                        }

                        position_ += 2;

                        uint32_t low = 0;

                        if (!parse_hex4(low) ||
                            low < 0xDC00 || low > 0xDFFF) {
                            return false;
                        }

                        codepoint = 0x10000 +
                            ((codepoint - 0xD800) << 10) +
                            (low - 0xDC00);

                    } else if (codepoint >= 0xDC00 &&
                               codepoint <= 0xDFFF) {
                        return false;
                    }

                    append_utf8(output, codepoint);
                    break;
                }

                default:
                    return false;
            }
        }

        return false;
    }

    bool skip_value(size_t depth) {
        if (depth > 64 || position_ >= input_.size()) {
            return false;
        }

        skip_whitespace();

        if (position_ >= input_.size()) {
            return false;
        }

        char c = input_[position_];

        if (c == '"') {
            std::string ignored;
            return parse_string(ignored);
        }

        if (c == '{') {
            ++position_;
            skip_whitespace();

            if (consume('}')) {
                return true;
            }

            while (position_ < input_.size()) {
                std::string key;

                if (!parse_string(key)) {
                    return false;
                }

                skip_whitespace();

                if (!consume(':')) {
                    return false;
                }

                if (!skip_value(depth + 1)) {
                    return false;
                }

                skip_whitespace();

                if (consume('}')) {
                    return true;
                }

                if (!consume(',')) {
                    return false;
                }

                skip_whitespace();
            }

            return false;
        }

        if (c == '[') {
            ++position_;
            skip_whitespace();

            if (consume(']')) {
                return true;
            }

            while (position_ < input_.size()) {
                if (!skip_value(depth + 1)) {
                    return false;
                }

                skip_whitespace();

                if (consume(']')) {
                    return true;
                }

                if (!consume(',')) {
                    return false;
                }
            }

            return false;
        }

        const char* literals[] = {
            "true", "false", "null"
        };

        for (const char* literal : literals) {
            size_t length = 0;

            while (literal[length] != '\0') {
                ++length;
            }

            if (input_.compare(position_, length, literal) == 0) {
                position_ += length;
                return true;
            }
        }

        size_t start = position_;

        if (consume('-')) {}

        if (position_ >= input_.size()) {
            return false;
        }

        if (input_[position_] == '0') {
            ++position_;
        } else if (input_[position_] >= '1' &&
                   input_[position_] <= '9') {
            while (position_ < input_.size() &&
                   input_[position_] >= '0' &&
                   input_[position_] <= '9') {
                ++position_;
            }
        } else {
            return false;
        }

        if (position_ < input_.size() &&
            input_[position_] == '.') {
            ++position_;

            size_t digits = position_;

            while (position_ < input_.size() &&
                   input_[position_] >= '0' &&
                   input_[position_] <= '9') {
                ++position_;
            }

            if (digits == position_) return false;
        }

        if (position_ < input_.size() &&
            (input_[position_] == 'e' ||
             input_[position_] == 'E')) {
            ++position_;

            if (position_ < input_.size() &&
                (input_[position_] == '+' ||
                 input_[position_] == '-')) {
                ++position_;
            }

            size_t digits = position_;

            while (position_ < input_.size() &&
                   input_[position_] >= '0' &&
                   input_[position_] <= '9') {
                ++position_;
            }

            if (digits == position_) return false;
        }

        return position_ > start;
    }
};

}

Dataset::Dataset() = default;

bool Dataset::load(
    const std::string& path,
    const DatasetConfig& config,
    std::string* error
) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };

    if (path.empty()) {
        return fail("Dataset path is empty");
    }

    if (config.max_line_length == 0) {
        return fail("Maximum line length must be positive");
    }

    if (config.format == DatasetFormat::JSONL &&
        config.text_field.empty()) {
        return fail("JSONL text field cannot be empty");
    }

    if (config.format != DatasetFormat::TXT &&
        config.format != DatasetFormat::JSONL) {
        return fail("Unsupported dataset format");
    }

    std::ifstream file(path, std::ios::binary);

    if (!file.is_open()) {
        return fail("Cannot open dataset file: " + path);
    }

    std::vector<std::string> loaded;
    std::string line;
    size_t line_number = 0;

    while (std::getline(file, line)) {
        ++line_number;

        if (line.size() > config.max_line_length) {
            return fail(
                "Line " + std::to_string(line_number) +
                " exceeds maximum length"
            );
        }

        std::string sample;

        if (config.format == DatasetFormat::TXT) {
            sample = config.trim_whitespace
                ? trim(line)
                : line;
        } else {
            JsonParser parser(line);

            if (!parser.parse_text_field(
                    config.text_field, sample)) {
                return fail(
                    "Invalid JSONL or missing string field '" +
                    config.text_field + "' at line " +
                    std::to_string(line_number)
                );
            }

            if (config.trim_whitespace) {
                sample = trim(sample);
            }
        }

        if (config.skip_empty_lines && sample.empty()) {
            continue;
        }

        if (config.max_samples > 0 &&
            loaded.size() >= config.max_samples) {
            break;
        }

        loaded.push_back(std::move(sample));
    }

    if (file.bad()) {
        return fail("Error while reading dataset file");
    }

    samples_.swap(loaded);

    if (error) error->clear();

    return true;
}

void Dataset::clear() {
    samples_.clear();
}

size_t Dataset::size() const {
    return samples_.size();
}

bool Dataset::empty() const {
    return samples_.empty();
}

const std::string& Dataset::at(size_t index) const {
    return samples_.at(index);
}

const std::vector<std::string>& Dataset::samples() const {
    return samples_;
}

}
}

#include "dataset_stream.h"

#include <cstdint>
#include <exception>
#include <stdexcept>
#include <utility>

namespace nm {
namespace data {
namespace {

bool is_space(char c) {
    return c == ' ' || c == '\t' ||
           c == '\r' || c == '\n';
}

std::string trim_copy(const std::string& value) {
    size_t first = 0;
    size_t last = value.size();

    while (first < last && is_space(value[first])) ++first;
    while (last > first && is_space(value[last - 1])) --last;

    return value.substr(first, last - first);
}

void append_utf8(std::string& output, uint32_t codepoint) {
    if (codepoint <= 0x7F) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

uint32_t read_hex4(const std::string& text, size_t& pos) {
    if (pos + 4 > text.size()) {
        throw std::runtime_error("Incomplete JSON Unicode escape");
    }

    uint32_t value = 0;

    for (int i = 0; i < 4; ++i) {
        int digit = hex_value(text[pos++]);

        if (digit < 0) {
            throw std::runtime_error("Invalid JSON Unicode escape");
        }

        value = (value << 4) | static_cast<uint32_t>(digit);
    }

    return value;
}

std::string parse_json_string(
    const std::string& text,
    size_t& pos
) {
    if (pos >= text.size() || text[pos] != '"') {
        throw std::runtime_error("Expected JSON string");
    }

    ++pos;
    std::string output;

    while (pos < text.size()) {
        unsigned char c = static_cast<unsigned char>(text[pos++]);

        if (c == '"') return output;

        if (c < 0x20) {
            throw std::runtime_error("Control character in JSON string");
        }

        if (c != '\\') {
            output.push_back(static_cast<char>(c));
            continue;
        }

        if (pos >= text.size()) {
            throw std::runtime_error("Incomplete JSON escape");
        }

        char escaped = text[pos++];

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
                uint32_t cp = read_hex4(text, pos);

                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (pos + 2 > text.size() ||
                        text[pos] != '\\' ||
                        text[pos + 1] != 'u') {
                        throw std::runtime_error(
                            "Missing JSON low surrogate"
                        );
                    }

                    pos += 2;
                    uint32_t low = read_hex4(text, pos);

                    if (low < 0xDC00 || low > 0xDFFF) {
                        throw std::runtime_error(
                            "Invalid JSON low surrogate"
                        );
                    }

                    cp = 0x10000 +
                         ((cp - 0xD800) << 10) +
                         (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    throw std::runtime_error(
                        "Unexpected JSON low surrogate"
                    );
                }

                append_utf8(output, cp);
                break;
            }

            default:
                throw std::runtime_error("Invalid JSON escape");
        }
    }

    throw std::runtime_error("Unterminated JSON string");
}

void skip_space(const std::string& text, size_t& pos) {
    while (pos < text.size() && is_space(text[pos])) ++pos;
}

}

DatasetStream::DatasetStream()
    : samples_read_(0),
      opened_(false) {}

bool DatasetStream::open(
    const std::string& path,
    const DatasetConfig& config,
    std::string* error
) {
    close();

    try {
        if (config.max_line_length == 0) {
            throw std::runtime_error("Maximum line length is zero");
        }

        if (config.format != DatasetFormat::TXT &&
            config.format != DatasetFormat::JSONL) {
            throw std::runtime_error("Unsupported dataset format");
        }

        file_.open(path);

        if (!file_.is_open()) {
            throw std::runtime_error("Cannot open dataset file");
        }

        config_ = config;
        samples_read_ = 0;
        opened_ = true;

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        close();
        if (error) *error = e.what();
        return false;
    }
}

bool DatasetStream::parse_jsonl(
    const std::string& line,
    std::string& output,
    std::string* error
) const {
    try {
        size_t pos = 0;
        skip_space(line, pos);

        if (pos >= line.size() || line[pos++] != '{') {
            throw std::runtime_error("JSONL row must be an object");
        }

        bool found = false;
        std::string extracted;

        skip_space(line, pos);

        while (pos < line.size() && line[pos] != '}') {
            std::string key = parse_json_string(line, pos);

            skip_space(line, pos);

            if (pos >= line.size() || line[pos++] != ':') {
                throw std::runtime_error("Expected colon after JSON key");
            }

            skip_space(line, pos);

            if (key == config_.text_field) {
                if (found) {
                    throw std::runtime_error("Duplicate text field");
                }

                if (pos >= line.size() || line[pos] != '"') {
                    throw std::runtime_error(
                        "Dataset text field must be a string"
                    );
                }

                extracted = parse_json_string(line, pos);
                found = true;
            } else {
                if (pos < line.size() && line[pos] == '"') {
                    parse_json_string(line, pos);
                } else {
                    size_t start = pos;
                    int depth = 0;
                    bool in_string = false;
                    bool escaped = false;

                    while (pos < line.size()) {
                        char c = line[pos];

                        if (in_string) {
                            if (escaped) {
                                escaped = false;
                            } else if (c == '\\') {
                                escaped = true;
                            } else if (c == '"') {
                                in_string = false;
                            }
                            ++pos;
                            continue;
                        }

                        if (c == '"') {
                            in_string = true;
                            ++pos;
                        } else if (c == '{' || c == '[') {
                            ++depth;
                            ++pos;
                        } else if (c == '}' || c == ']') {
                            if (depth == 0) break;
                            --depth;
                            ++pos;
                        } else if (c == ',' && depth == 0) {
                            break;
                        } else {
                            ++pos;
                        }
                    }

                    if (pos == start) {
                        throw std::runtime_error("Invalid JSON value");
                    }
                }
            }

            skip_space(line, pos);

            if (pos < line.size() && line[pos] == ',') {
                ++pos;
                skip_space(line, pos);
                continue;
            }

            break;
        }

        if (pos >= line.size() || line[pos++] != '}') {
            throw std::runtime_error("Unterminated JSON object");
        }

        skip_space(line, pos);

        if (pos != line.size()) {
            throw std::runtime_error("Unexpected data after JSON object");
        }

        if (!found) {
            throw std::runtime_error("Text field not found in JSONL row");
        }

        output = std::move(extracted);

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool DatasetStream::next(
    std::string& sample,
    bool& has_sample,
    std::string* error
) {
    has_sample = false;

    try {
        if (!opened_ || !file_.is_open()) {
            throw std::runtime_error("Dataset stream is not open");
        }

        if (config_.max_samples > 0 &&
            samples_read_ >= config_.max_samples) {
            if (error) error->clear();
            return true;
        }

        std::string line;

        while (std::getline(file_, line)) {
            if (line.size() > config_.max_line_length) {
                throw std::runtime_error("Dataset line exceeds maximum length");
            }

            std::string value;

            if (config_.format == DatasetFormat::TXT) {
                value = line;
            } else {
                if (!parse_jsonl(line, value, error)) {
                    return false;
                }
            }

            if (config_.trim_whitespace) {
                value = trim_copy(value);
            }

            if (config_.skip_empty_lines && value.empty()) {
                continue;
            }

            sample = std::move(value);
            ++samples_read_;
            has_sample = true;

            if (error) error->clear();
            return true;
        }

        if (file_.bad()) {
            throw std::runtime_error("Error while reading dataset");
        }

        if (error) error->clear();
        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

void DatasetStream::close() {
    if (file_.is_open()) file_.close();
    samples_read_ = 0;
    opened_ = false;
}

bool DatasetStream::is_open() const {
    return opened_ && file_.is_open();
}

size_t DatasetStream::samples_read() const {
    return samples_read_;
}

bool StreamingTokenizationPipeline::run(
    DatasetStream& stream,
    const TokenizerTrainer& trainer,
    std::vector<std::vector<int>>& output,
    StreamingTokenizationResult* result,
    std::string* error,
    size_t max_samples
) const {
    try {
        if (!stream.is_open()) {
            throw std::runtime_error("Dataset stream is not open");
        }

        if (!trainer.trained()) {
            throw std::runtime_error("Tokenizer is not trained");
        }

        std::vector<std::vector<int>> encoded;
        StreamingTokenizationResult stats;

        while (max_samples == 0 ||
               stats.samples_processed < max_samples) {
            std::string sample;
            bool has_sample = false;

            if (!stream.next(sample, has_sample, error)) {
                return false;
            }

            if (!has_sample) break;

            std::vector<int> ids = trainer.encode(sample);

            if (ids.size() >
                static_cast<size_t>(-1) - stats.tokens_processed) {
                throw std::runtime_error("Token count overflow");
            }

            stats.tokens_processed += ids.size();
            ++stats.samples_processed;
            encoded.push_back(std::move(ids));
        }

        if (stats.samples_processed == 0) {
            throw std::runtime_error("No samples were processed");
        }

        output.swap(encoded);

        if (result) *result = stats;
        if (error) error->clear();

        return true;

    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

}
}

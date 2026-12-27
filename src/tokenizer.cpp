#include "tokenizer.h"

#include <fstream>
#include <stdexcept>
#include <cstdint>
#include <limits>
#include <algorithm>
#include <memory>
#include <unicode/regex.h>
#include <unicode/unistr.h>
#include <unicode/stringpiece.h>

namespace nm {

static const char HEX[] = "0123456789ABCDEF";

static std::string to_hex(const std::string& input) {
    std::string output;
    output.reserve(input.size() * 2);

    for (unsigned char c : input) {
        output.push_back(HEX[c >> 4]);
        output.push_back(HEX[c & 15]);
    }

    return output;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool from_hex(
    const std::string& input,
    std::string& output
) {
    if (input.size() % 2 != 0) return false;

    output.clear();
    output.reserve(input.size() / 2);

    for (size_t i = 0; i < input.size(); i += 2) {
        int high = hex_value(input[i]);
        int low = hex_value(input[i + 1]);

        if (high < 0 || low < 0) return false;

        output.push_back(
            static_cast<char>((high << 4) | low)
        );
    }

    return true;
}

// Length-prefixed key avoids collisions, including binary bytes.
static std::string bpe_pair_key(
    const std::string& left,
    const std::string& right
) {
    return std::to_string(left.size()) + ":" + left + right;
}


static std::string utf8_from_codepoint(uint32_t cp) {
    std::string out;

    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }

    return out;
}

static std::string bytelevel_symbol(unsigned char value) {
    uint32_t cp = value;

    if (!((value >= 33 && value <= 126) ||
          (value >= 161 && value <= 172) ||
          (value >= 174 && value <= 255))) {
        cp = 256 + value;
    }

    return utf8_from_codepoint(cp);
}

static bool utf8_next(
    const std::string& text,
    size_t& position,
    std::string& symbol
) {
    if (position >= text.size()) return false;

    unsigned char first =
        static_cast<unsigned char>(text[position]);

    size_t length = 0;

    if (first <= 0x7F) length = 1;
    else if (first >= 0xC2 && first <= 0xDF) length = 2;
    else if (first >= 0xE0 && first <= 0xEF) length = 3;
    else if (first >= 0xF0 && first <= 0xF4) length = 4;
    else return false;

    if (length > text.size() - position) return false;

    for (size_t i = 1; i < length; ++i) {
        unsigned char c =
            static_cast<unsigned char>(text[position + i]);

        if ((c & 0xC0) != 0x80) return false;
    }

    if (length == 3) {
        unsigned char second =
            static_cast<unsigned char>(text[position + 1]);

        if ((first == 0xE0 && second < 0xA0) ||
            (first == 0xED && second >= 0xA0)) {
            return false;
        }
    }

    if (length == 4) {
        unsigned char second =
            static_cast<unsigned char>(text[position + 1]);

        if ((first == 0xF0 && second < 0x90) ||
            (first == 0xF4 && second >= 0x90)) {
            return false;
        }
    }

    symbol.assign(text, position, length);
    position += length;
    return true;
}

static bool bytelevel_byte(
    const std::string& symbol,
    unsigned char& output
) {
    for (int i = 0; i < 256; ++i) {
        if (bytelevel_symbol(static_cast<unsigned char>(i)) == symbol) {
            output = static_cast<unsigned char>(i);
            return true;
        }
    }

    return false;
}


static std::vector<std::string> llama3_pretokenize(
    const std::string& input
) {
    if (input.empty()) return {};

    static const std::unique_ptr<icu::RegexPattern> pattern = []() {
        UErrorCode status = U_ZERO_ERROR;

        const icu::UnicodeString expression =
            icu::UnicodeString::fromUTF8(
                icu::StringPiece(
                    R"REGEX((?i:'s|'t|'re|'ve|'m|'ll|'d)|[^\r\n\p{L}\p{N}]?+\p{L}+|\p{N}{1,3}| ?[^\s\p{L}\p{N}]++[\r\n]*|\s*[\r\n]|\s+(?!\S)|\s+)REGEX"
                )
            );

        std::unique_ptr<icu::RegexPattern> compiled(
            icu::RegexPattern::compile(
                expression,
                0,
                status
            )
        );

        if (U_FAILURE(status) || !compiled) {
            throw std::runtime_error(
                "Failed to compile Llama 3 pretokenizer regex"
            );
        }

        return compiled;
    }();

    UErrorCode status = U_ZERO_ERROR;

    const icu::UnicodeString text =
        icu::UnicodeString::fromUTF8(
            icu::StringPiece(input)
        );

    std::unique_ptr<icu::RegexMatcher> matcher(
        pattern->matcher(text, status)
    );

    if (U_FAILURE(status) || !matcher) {
        throw std::runtime_error(
            "Failed to create Llama 3 regex matcher"
        );
    }

    std::vector<std::string> pieces;

    auto append_piece = [&](int32_t begin, int32_t end) {
        if (end <= begin) return;

        icu::UnicodeString part = text.tempSubStringBetween(
            begin,
            end
        );

        std::string utf8;
        part.toUTF8String(utf8);

        if (!utf8.empty()) {
            pieces.push_back(std::move(utf8));
        }
    };

    int32_t cursor = 0;

    while (matcher->find(status)) {
        if (U_FAILURE(status)) {
            throw std::runtime_error(
                "Llama 3 regex matching failed"
            );
        }

        const int32_t begin = matcher->start(status);
        const int32_t end = matcher->end(status);

        if (U_FAILURE(status) || begin < cursor || end < begin) {
            throw std::runtime_error(
                "Invalid Llama 3 regex match range"
            );
        }

        if (begin > cursor) {
            append_piece(cursor, begin);
        }

        append_piece(begin, end);
        cursor = end;
    }

    if (U_FAILURE(status)) {
        throw std::runtime_error(
            "Llama 3 regex iteration failed"
        );
    }

    if (cursor < text.length()) {
        append_piece(cursor, text.length());
    }

    if (pieces.empty()) {
        pieces.push_back(input);
    }

    return pieces;
}

Tokenizer::Tokenizer()
    : bos_id_(-1),
      eos_id_(-1),
      unk_id_(-1),
      bpe_mode_(false),
      byte_level_mode_(false),
      llama3_pretokenizer_mode_(false) {

    for (int i = 0; i < 256; ++i) {
        byte_ids_[i] = -1;
    }
}

void Tokenizer::clear() {
    vocabulary_.clear();
    token_to_id_.clear();
    special_tokens_.clear();

    bos_id_ = -1;
    eos_id_ = -1;
    unk_id_ = -1;

    bpe_mode_ = false;
    byte_level_mode_ = false;
    llama3_pretokenizer_mode_ = false;
    bpe_merges_.clear();
    bpe_merge_ranks_.clear();

    for (int i = 0; i < 256; ++i) {
        byte_ids_[i] = -1;
    }
}

int Tokenizer::add_token(const std::string& value) {
    if (value.empty()) {
        throw std::invalid_argument("Empty token is not allowed");
    }

    auto found = token_to_id_.find(value);

    if (found != token_to_id_.end()) {
        int id = found->second;

        if (value.size() == 1 && !special_tokens_[id]) {
            unsigned char byte =
                static_cast<unsigned char>(value[0]);
            byte_ids_[byte] = id;
        }

        return id;
    }

    if (vocabulary_.size() >=
        static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("Vocabulary is too large");
    }

    int id = static_cast<int>(vocabulary_.size());

    vocabulary_.push_back(value);
    token_to_id_[value] = id;
    special_tokens_.push_back(false);

    if (value.size() == 1) {
        unsigned char byte =
            static_cast<unsigned char>(value[0]);
        byte_ids_[byte] = id;
    }

    return id;
}

int Tokenizer::add_special_token(const std::string& value) {
    int id = add_token(value);

    special_tokens_[id] = true;

    if (value.size() == 1) {
        unsigned char byte =
            static_cast<unsigned char>(value[0]);

        if (byte_ids_[byte] == id) {
            byte_ids_[byte] = -1;
        }
    }

    return id;
}

void Tokenizer::set_bos_token(const std::string& value) {
    bos_id_ = add_special_token(value);
}

void Tokenizer::set_eos_token(const std::string& value) {
    eos_id_ = add_special_token(value);
}

void Tokenizer::set_unk_token(const std::string& value) {
    unk_id_ = add_special_token(value);
}

int Tokenizer::bos_id() const { return bos_id_; }
int Tokenizer::eos_id() const { return eos_id_; }
int Tokenizer::unk_id() const { return unk_id_; }

void Tokenizer::rebuild_byte_ids() {
    for (int i = 0; i < 256; ++i) {
        byte_ids_[i] = -1;
    }

    for (size_t i = 0; i < vocabulary_.size(); ++i) {
        if (special_tokens_[i]) continue;

        if (vocabulary_[i].size() == 1) {
            unsigned char byte =
                static_cast<unsigned char>(vocabulary_[i][0]);
            byte_ids_[byte] = static_cast<int>(i);
        }
    }
}

void Tokenizer::enable_byte_fallback() {
    for (int i = 0; i < 256; ++i) {
        std::string byte(
            1,
            static_cast<char>(static_cast<unsigned char>(i))
        );

        auto found = token_to_id_.find(byte);

        if (found != token_to_id_.end()) {
            int id = found->second;

            if (!special_tokens_[id]) {
                byte_ids_[i] = id;
            }
            continue;
        }

        byte_ids_[i] = add_token(byte);
    }
}

void Tokenizer::enable_bpe() {
    bpe_mode_ = true;
}

bool Tokenizer::is_bpe() const {
    return bpe_mode_;
}


void Tokenizer::enable_byte_level_bpe() {
    bpe_mode_ = true;
    byte_level_mode_ = true;
}

bool Tokenizer::is_byte_level() const {
    return byte_level_mode_;
}

void Tokenizer::enable_llama3_pretokenizer() {
    enable_byte_level_bpe();
    llama3_pretokenizer_mode_ = true;
}

bool Tokenizer::is_llama3_pretokenizer() const {
    return llama3_pretokenizer_mode_;
}

void Tokenizer::enable_byte_level_fallback() {
    enable_byte_level_bpe();

    for (int i = 0; i < 256; ++i) {
        add_token(bytelevel_symbol(static_cast<unsigned char>(i)));
    }
}

bool Tokenizer::add_bpe_merge(
    const std::string& left,
    const std::string& right
) {
    if (left.empty() || right.empty()) return false;

    if (!bpe_mode_) return false;

    if (left.size() >
        std::numeric_limits<size_t>::max() - right.size()) {
        return false;
    }

    const std::string merged = left + right;

    auto left_it = token_to_id_.find(left);
    auto right_it = token_to_id_.find(right);
    auto merged_it = token_to_id_.find(merged);

    if (left_it == token_to_id_.end() ||
        right_it == token_to_id_.end() ||
        merged_it == token_to_id_.end()) {
        return false;
    }

    if (special_tokens_[left_it->second] ||
        special_tokens_[right_it->second] ||
        special_tokens_[merged_it->second]) {
        return false;
    }

    const std::string key = bpe_pair_key(left, right);

    if (bpe_merge_ranks_.find(key) != bpe_merge_ranks_.end()) {
        return false;
    }

    size_t rank = bpe_merges_.size();

    bpe_merges_.push_back({left, right});
    bpe_merge_ranks_.emplace(key, rank);

    return true;
}

// Apply Llama 3 pretokenization before ByteLevel and BPE.
std::vector<int> Tokenizer::encode_bpe_segment(
    const std::string& segment
) const {
    if (!llama3_pretokenizer_mode_) {
        return encode_bpe_segment_raw(segment);
    }

    std::vector<int> result;
    const auto pieces = llama3_pretokenize(segment);

    for (const auto& piece : pieces) {
        auto ids = encode_bpe_segment_raw(piece);
        result.insert(result.end(), ids.begin(), ids.end());
    }

    return result;
}

// Apply BPE merges in ascending rank order.
std::vector<int> Tokenizer::encode_bpe_segment_raw(
    const std::string& segment
) const {
    std::vector<int> result;

    if (segment.empty()) return result;

    std::vector<std::string> symbols;
    symbols.reserve(segment.size());

    for (unsigned char byte : segment) {
        if (byte_level_mode_) {
            symbols.push_back(bytelevel_symbol(byte));
        } else {
            symbols.emplace_back(1, static_cast<char>(byte));
        }
    }

    while (symbols.size() > 1) {
        size_t best_rank = std::numeric_limits<size_t>::max();
        size_t best_position = symbols.size();

        for (size_t i = 0; i + 1 < symbols.size(); ++i) {
            auto found = bpe_merge_ranks_.find(
                bpe_pair_key(symbols[i], symbols[i + 1])
            );

            if (found != bpe_merge_ranks_.end() &&
                found->second < best_rank) {
                best_rank = found->second;
                best_position = i;
            }
        }

        if (best_position == symbols.size()) break;

        symbols[best_position] += symbols[best_position + 1];

        symbols.erase(
            symbols.begin() +
            static_cast<std::ptrdiff_t>(best_position + 1)
        );
    }

    for (const std::string& symbol : symbols) {
        auto found = token_to_id_.find(symbol);

        if (found != token_to_id_.end() &&
            found->second >= 0 &&
            static_cast<size_t>(found->second) < special_tokens_.size() &&
            !special_tokens_[found->second]) {
            result.push_back(found->second);
            continue;
        }

        // Recover the complete symbol locally before modifying result.
        std::vector<int> recovered_ids;
        recovered_ids.reserve(symbol.size());

        bool recovered = true;

        if (byte_level_mode_) {
            size_t position = 0;

            while (position < symbol.size()) {
                std::string part;

                if (!utf8_next(symbol, position, part)) {
                    recovered = false;
                    break;
                }

                auto found_part = token_to_id_.find(part);

                if (found_part == token_to_id_.end() ||
                    special_tokens_[found_part->second]) {
                    recovered = false;
                    break;
                }

                recovered_ids.push_back(found_part->second);
            }
        } else {
            for (unsigned char byte : symbol) {
                int id = byte_ids_[byte];

                if (id < 0) {
                    std::string raw(1, static_cast<char>(byte));
                    auto byte_it = token_to_id_.find(raw);

                    if (byte_it != token_to_id_.end() &&
                        byte_it->second >= 0 &&
                        static_cast<size_t>(byte_it->second) <
                            special_tokens_.size() &&
                        !special_tokens_[byte_it->second]) {
                        id = byte_it->second;
                    }
                }

                if (id < 0) {
                    recovered = false;
                    break;
                }

                recovered_ids.push_back(id);
            }
        }

        if (recovered) {
            result.insert(
                result.end(),
                recovered_ids.begin(),
                recovered_ids.end()
            );
        } else if (unk_id_ >= 0) {
            result.push_back(unk_id_);
        } else {
            throw std::runtime_error(
                "BPE symbol is missing from vocabulary and byte fallback"
            );
        }
    }

    return result;
}

std::vector<int> Tokenizer::encode(
    const std::string& text,
    bool add_bos,
    bool add_eos
) const {
    std::vector<int> result;

    if (add_bos && bos_id_ >= 0) {
        result.push_back(bos_id_);
    }

    if (!bpe_mode_) {
        size_t position = 0;

        while (position < text.size()) {
            int best_id = -1;
            size_t best_length = 0;

            for (size_t id = 0; id < vocabulary_.size(); ++id) {
                const std::string& candidate = vocabulary_[id];

                if (candidate.empty() ||
                    candidate.size() <= best_length ||
                    candidate.size() > text.size() - position) {
                    continue;
                }

                if (text.compare(
                    position,
                    candidate.size(),
                    candidate
                ) == 0) {
                    best_id = static_cast<int>(id);
                    best_length = candidate.size();
                }
            }

            if (best_id >= 0) {
                result.push_back(best_id);
                position += best_length;
                continue;
            }

            unsigned char byte =
                static_cast<unsigned char>(text[position]);

            int byte_id = byte_ids_[byte];

            if (byte_id < 0) {
                std::string raw(
                    1,
                    static_cast<char>(byte)
                );

                auto found = token_to_id_.find(raw);

                if (found != token_to_id_.end() &&
                    !special_tokens_[found->second]) {
                    byte_id = found->second;
                }
            }

            if (byte_id >= 0) {
                result.push_back(byte_id);
            } else if (unk_id_ >= 0) {
                result.push_back(unk_id_);
            } else {
                throw std::runtime_error(
                    "Unknown byte " +
                    std::to_string(static_cast<int>(byte)) +
                    " at position " + std::to_string(position) +
                    ". Call enable_byte_fallback() before encode()."
                );
            }

            ++position;
        }
    } else {
        size_t position = 0;
        size_t segment_start = 0;

        while (position < text.size()) {
            int special_id = -1;
            size_t special_length = 0;

            for (size_t id = 0; id < vocabulary_.size(); ++id) {
                if (!special_tokens_[id]) continue;

                const std::string& candidate = vocabulary_[id];

                if (candidate.size() <= special_length ||
                    candidate.size() > text.size() - position) {
                    continue;
                }

                if (text.compare(
                    position,
                    candidate.size(),
                    candidate
                ) == 0) {
                    special_id = static_cast<int>(id);
                    special_length = candidate.size();
                }
            }

            if (special_id < 0) {
                ++position;
                continue;
            }

            if (position > segment_start) {
                std::vector<int> encoded = encode_bpe_segment(
                    text.substr(segment_start, position - segment_start)
                );

                result.insert(
                    result.end(),
                    encoded.begin(),
                    encoded.end()
                );
            }

            result.push_back(special_id);
            position += special_length;
            segment_start = position;
        }

        if (segment_start < text.size()) {
            std::vector<int> encoded = encode_bpe_segment(
                text.substr(segment_start)
            );

            result.insert(
                result.end(),
                encoded.begin(),
                encoded.end()
            );
        }
    }

    if (add_eos && eos_id_ >= 0) {
        result.push_back(eos_id_);
    }

    return result;
}

std::string Tokenizer::decode(
    const std::vector<int>& ids,
    bool skip_special_tokens
) const {
    std::string result;

    for (int id : ids) {
        if (id < 0 ||
            static_cast<size_t>(id) >= vocabulary_.size()) {
            throw std::out_of_range("Invalid token ID");
        }

        if (skip_special_tokens && special_tokens_[id]) {
            continue;
        }

        if (byte_level_mode_ && !special_tokens_[id]) {
            const std::string& value = vocabulary_[id];
            size_t position = 0;

            while (position < value.size()) {
                std::string part;

                if (!utf8_next(value, position, part)) {
                    throw std::runtime_error(
                        "Invalid UTF-8 in ByteLevel token"
                    );
                }

                unsigned char byte = 0;

                if (!bytelevel_byte(part, byte)) {
                    throw std::runtime_error(
                        "Unknown GPT-2 ByteLevel symbol"
                    );
                }

                result.push_back(static_cast<char>(byte));
            }
        } else {
            result += vocabulary_[id];
        }
    }

    return result;
}

// V1 saver remains unchanged for legacy compatibility.
bool Tokenizer::save(const std::string& path) const {
    std::ofstream file(path, std::ios::binary);

    if (!file.is_open()) return false;

    file << "GEMIND_VOCAB_1\n";
    file << bos_id_ << " " << eos_id_ << " " << unk_id_ << "\n";
    file << vocabulary_.size() << "\n";

    for (size_t i = 0; i < vocabulary_.size(); ++i) {
        file << (special_tokens_[i] ? "S " : "T ")
             << to_hex(vocabulary_[i]) << "\n";
    }

    file.flush();
    return file.good();
}

bool Tokenizer::save_bpe(const std::string& path) const {
    if (!bpe_mode_) return false;

    std::ofstream file(path, std::ios::binary);

    if (!file.is_open()) return false;

    file << (byte_level_mode_
        ? "GEMIND_TOKENIZER_3\n"
        : "GEMIND_TOKENIZER_2\n");

    file << bos_id_ << " " << eos_id_ << " " << unk_id_ << "\n";
    file << vocabulary_.size() << "\n";

    for (size_t i = 0; i < vocabulary_.size(); ++i) {
        file << (special_tokens_[i] ? "S " : "T ")
             << to_hex(vocabulary_[i]) << "\n";
    }

    if (byte_level_mode_) {
        file << (llama3_pretokenizer_mode_ ? 3 : 1) << "\n";
    }

    file << bpe_merges_.size() << "\n";

    for (const auto& merge : bpe_merges_) {
        file << to_hex(merge.first) << " "
             << to_hex(merge.second) << "\n";
    }

    file.flush();
    return file.good();
}

bool Tokenizer::load(const std::string& path) {
    std::ifstream file(path, std::ios::binary);

    if (!file.is_open()) return false;

    std::string header;

    if (!std::getline(file, header)) return false;

    const bool is_v1 =
        header == "GEMIND_VOCAB_1" ||
        header == "NANOMIND_VOCAB_1";

    const bool is_v2 =
        header == "GEMIND_TOKENIZER_2";

    const bool is_v3 =
        header == "GEMIND_TOKENIZER_3";

    if (!is_v1 && !is_v2 && !is_v3) return false;

    int new_bos = -1;
    int new_eos = -1;
    int new_unk = -1;

    if (!(file >> new_bos >> new_eos >> new_unk)) {
        return false;
    }

    size_t count = 0;

    if (!(file >> count) || count > 10000000) {
        return false;
    }

    std::string line;
    std::getline(file, line);

    Tokenizer temporary;

    for (size_t i = 0; i < count; ++i) {
        if (!std::getline(file, line)) return false;

        if (line.size() < 2 || line[1] != ' ') {
            return false;
        }

        bool special = line[0] == 'S';

        if (!special && line[0] != 'T') {
            return false;
        }

        std::string value;

        if (!from_hex(line.substr(2), value) ||
            value.empty() ||
            temporary.contains(value)) {
            return false;
        }

        int id = temporary.add_token(value);

        if (special) {
            temporary.special_tokens_[id] = true;
        }
    }

    auto valid_id = [&](int id) {
        return id == -1 ||
            (id >= 0 &&
             static_cast<size_t>(id) <
             temporary.vocabulary_.size());
    };

    if (!valid_id(new_bos) ||
        !valid_id(new_eos) ||
        !valid_id(new_unk)) {
        return false;
    }

    if ((new_bos >= 0 && !temporary.special_tokens_[new_bos]) ||
        (new_eos >= 0 && !temporary.special_tokens_[new_eos]) ||
        (new_unk >= 0 && !temporary.special_tokens_[new_unk])) {
        return false;
    }

    temporary.bos_id_ = new_bos;
    temporary.eos_id_ = new_eos;
    temporary.unk_id_ = new_unk;

    if (is_v3) {
        int flags = 0;

        if (!(file >> flags) || (flags != 1 && flags != 3)) {
            return false;
        }

        std::getline(file, line);
        if (flags == 3) {
            temporary.enable_llama3_pretokenizer();
        } else {
            temporary.enable_byte_level_bpe();
        }

        for (int i = 0; i < 256; ++i) {
            if (!temporary.contains(
                bytelevel_symbol(static_cast<unsigned char>(i))
            )) {
                return false;
            }
        }
    }

    if (is_v2 || is_v3) {
        size_t merge_count = 0;

        if (!(file >> merge_count) ||
            merge_count > 10000000) {
            return false;
        }

        std::getline(file, line);

        temporary.enable_bpe();

        for (size_t i = 0; i < merge_count; ++i) {
            if (!std::getline(file, line)) return false;

            size_t separator = line.find(' ');

            if (separator == std::string::npos ||
                line.find(' ', separator + 1) != std::string::npos) {
                return false;
            }

            std::string left;
            std::string right;

            if (!from_hex(line.substr(0, separator), left) ||
                !from_hex(line.substr(separator + 1), right)) {
                return false;
            }

            if (!temporary.add_bpe_merge(left, right)) {
                return false;
            }
        }

        // Reject non-whitespace trailing data.
        while (std::getline(file, line)) {
            if (line.find_first_not_of(" \t\r") != std::string::npos) {
                return false;
            }
        }
    }

    temporary.rebuild_byte_ids();

    *this = temporary;
    return true;
}

size_t Tokenizer::vocab_size() const {
    return vocabulary_.size();
}

bool Tokenizer::contains(const std::string& value) const {
    return token_to_id_.find(value) != token_to_id_.end();
}

const std::string& Tokenizer::token(int id) const {
    if (id < 0 ||
        static_cast<size_t>(id) >= vocabulary_.size()) {
        throw std::out_of_range("Invalid token ID");
    }

    return vocabulary_[id];
}

}

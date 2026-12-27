#ifndef NANOMIND_TOKENIZER_H
#define NANOMIND_TOKENIZER_H

#include <string>
#include <vector>
#include <unordered_map>
#include <utility>

namespace nm {

class Tokenizer {
public:
    Tokenizer();

    int add_token(const std::string& token);
    int add_special_token(const std::string& token);

    void set_bos_token(const std::string& token);
    void set_eos_token(const std::string& token);
    void set_unk_token(const std::string& token);

    int bos_id() const;
    int eos_id() const;
    int unk_id() const;

    void enable_byte_fallback();
    void enable_bpe();
    void enable_byte_level_bpe();
    void enable_byte_level_fallback();
    bool is_byte_level() const;
    void enable_llama3_pretokenizer();
    bool is_llama3_pretokenizer() const;

    bool add_bpe_merge(
        const std::string& left,
        const std::string& right
    );

    bool is_bpe() const;
    bool save_bpe(const std::string& path) const;

    std::vector<int> encode(
        const std::string& text,
        bool add_bos = false,
        bool add_eos = false
    ) const;

    std::string decode(
        const std::vector<int>& ids,
        bool skip_special_tokens = true
    ) const;

    bool save(const std::string& path) const;
    bool load(const std::string& path);

    size_t vocab_size() const;
    bool contains(const std::string& token) const;

    const std::string& token(int id) const;

private:
    std::vector<std::string> vocabulary_;
    std::unordered_map<std::string, int> token_to_id_;
    std::vector<bool> special_tokens_;

    int bos_id_;
    int eos_id_;
    int unk_id_;

    int byte_ids_[256];

    bool bpe_mode_;
    bool byte_level_mode_;
    bool llama3_pretokenizer_mode_;

    std::vector<std::pair<std::string, std::string>> bpe_merges_;
    std::unordered_map<std::string, size_t> bpe_merge_ranks_;

    void rebuild_byte_ids();
    void clear();

    std::vector<int> encode_bpe_segment(
        const std::string& segment
    ) const;

    std::vector<int> encode_bpe_segment_raw(
        const std::string& segment
    ) const;
};

}

#endif

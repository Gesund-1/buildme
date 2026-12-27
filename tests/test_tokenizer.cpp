#include "tokenizer.h"

#include <iostream>
#include <fstream>
#include <cstdio>
#include <stdexcept>
#include <algorithm>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const char* name) {
    if (condition) {
        std::cout << "[PASS] " << name << "\n";
        ++passed;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++failed;
    }
}

void test_basic_encoding() {
    Tokenizer tokenizer;

    tokenizer.add_token("Nano");
    tokenizer.add_token("Mind");
    tokenizer.add_token(" ");
    tokenizer.enable_byte_fallback();

    std::string text = "NanoMind";

    auto ids = tokenizer.encode(text);

    check(
        tokenizer.decode(ids) == text,
        "Basic encode and decode"
    );
}

void test_longest_match() {
    Tokenizer tokenizer;

    int short_id = tokenizer.add_token("a");
    int long_id = tokenizer.add_token("ab");

    tokenizer.enable_byte_fallback();

    auto ids = tokenizer.encode("ab");

    check(
        ids.size() == 1 && ids[0] == long_id,
        "Longest match selected"
    );

    check(
        short_id != long_id,
        "Vocabulary IDs are unique"
    );
}

void test_special_tokens() {
    Tokenizer tokenizer;

    tokenizer.set_bos_token("<BOS>");
    tokenizer.set_eos_token("<EOS>");
    tokenizer.set_unk_token("<UNK>");

    tokenizer.enable_byte_fallback();

    auto ids = tokenizer.encode("hello", true, true);

    check(
        ids.size() == 7 &&
        ids.front() == tokenizer.bos_id() &&
        ids.back() == tokenizer.eos_id(),
        "BOS and EOS insertion"
    );

    check(
        tokenizer.decode(ids) == "hello",
        "Special tokens skipped during decode"
    );

    check(
        tokenizer.decode(ids, false) ==
            "<BOS>hello<EOS>",
        "Special tokens included during decode"
    );
}

void test_chat_special_tokens() {
    Tokenizer tokenizer;

    int user_id = tokenizer.add_special_token("<|user|>");
    int assistant_id = tokenizer.add_special_token("<|assistant|>");
    tokenizer.add_token("Halo");
    tokenizer.add_token(" dunia");
    tokenizer.enable_byte_fallback();

    auto ids = tokenizer.encode("<|user|>Halo dunia<|assistant|>");

    check(
        ids.size() == 4 &&
        ids[0] == user_id &&
        ids[3] == assistant_id,
        "Chat special tokens recognized as single tokens"
    );

    check(
        tokenizer.decode(ids) == "Halo dunia",
        "Chat special tokens skipped during decode"
    );

    check(
        tokenizer.decode(ids, false) ==
            "<|user|>Halo dunia<|assistant|>",
        "Chat special tokens preserved during decode"
    );
}

void test_utf8() {
    Tokenizer tokenizer;
    tokenizer.enable_byte_fallback();

    std::string text = "Halo Indonesia";

    auto ids = tokenizer.encode(text);

    check(
        tokenizer.decode(ids) == text,
        "UTF-8 byte fallback round trip"
    );
}

void test_save_load() {
    Tokenizer original;

    original.set_bos_token("<BOS>");
    original.set_eos_token("<EOS>");
    original.set_unk_token("<UNK>");

    original.add_token("Nano");
    original.add_token("Mind");
    original.enable_byte_fallback();

    std::string text = "NanoMind";

    auto before = original.encode(text, true, true);

    check(original.save("build/test_vocab.nmv"),
          "Vocabulary save");

    // Verify new header and legacy header compatibility.
    {
        std::ifstream input("build/test_vocab.nmv");
        std::string header;
        std::getline(input, header);
        check(
            header == "GEMIND_VOCAB_1",
            "New GeMind vocabulary header"
        );

        std::ifstream source("build/test_vocab.nmv");
        std::string ignored;
        std::getline(source, ignored);

        std::ofstream legacy("build/test_vocab_legacy.nmv");
        legacy << "NANOMIND_VOCAB_1\n" << source.rdbuf();
        legacy.close();

        Tokenizer legacy_loaded;
        check(
            legacy_loaded.load("build/test_vocab_legacy.nmv"),
            "Legacy NanoMind vocabulary load"
        );
        check(
            legacy_loaded.encode(text, true, true) == before,
            "Legacy vocabulary IDs preserved"
        );

        std::remove("build/test_vocab_legacy.nmv");
    }

    Tokenizer loaded;

    check(loaded.load("build/test_vocab.nmv"),
          "Vocabulary load");

    auto after = loaded.encode(text, true, true);

    check(
        before == after,
        "Vocabulary IDs preserved"
    );

    check(
        loaded.decode(after) == text,
        "Loaded vocabulary decode"
    );

    check(
        loaded.bos_id() == original.bos_id() &&
        loaded.eos_id() == original.eos_id() &&
        loaded.unk_id() == original.unk_id(),
        "Special token IDs preserved"
    );

    std::remove("build/test_vocab.nmv");
}


void test_bpe_core_and_v2() {
    Tokenizer tokenizer;

    const int a_id = tokenizer.add_token("a");
    const int b_id = tokenizer.add_token("b");
    const int c_id = tokenizer.add_token("c");
    const int ab_id = tokenizer.add_token("ab");
    const int abc_id = tokenizer.add_token("abc");
    const int eot_id = tokenizer.add_special_token("<|eot_id|>");

    tokenizer.enable_bpe();

    check(
        tokenizer.add_bpe_merge("a", "b"),
        "BPE first merge accepted"
    );

    check(
        tokenizer.add_bpe_merge("ab", "c"),
        "BPE second merge accepted"
    );

    check(
        !tokenizer.add_bpe_merge("a", "b"),
        "Duplicate BPE merge rejected"
    );

    auto ids = tokenizer.encode("abc");

    check(
        ids.size() == 1 && ids[0] == abc_id,
        "BPE applies merges in rank order"
    );

    auto with_special = tokenizer.encode("abc<|eot_id|>");

    check(
        with_special.size() == 2 &&
        with_special[0] == abc_id &&
        with_special[1] == eot_id,
        "BPE preserves special token boundaries"
    );

    check(
        tokenizer.decode(with_special) == "abc",
        "BPE decode skips special tokens"
    );

    check(
        tokenizer.decode(with_special, false) ==
            "abc<|eot_id|>",
        "BPE decode can retain special tokens"
    );

    check(
        a_id != b_id && b_id != c_id &&
        ab_id != abc_id,
        "BPE vocabulary IDs remain unique"
    );

    check(
        tokenizer.save_bpe("build/test_bpe_v2.nmv"),
        "BPE V2 save"
    );

    {
        std::ifstream input("build/test_bpe_v2.nmv");
        std::string header;
        std::getline(input, header);

        check(
            header == "GEMIND_TOKENIZER_2",
            "BPE V2 format header"
        );
    }

    Tokenizer loaded;

    check(
        loaded.load("build/test_bpe_v2.nmv"),
        "BPE V2 load"
    );

    check(
        loaded.is_bpe(),
        "BPE mode restored after load"
    );

    check(
        loaded.encode("abc") == ids,
        "BPE token IDs preserved after load"
    );

    check(
        loaded.encode("abc<|eot_id|>") == with_special,
        "BPE special token IDs preserved after load"
    );

    check(
        loaded.decode(with_special, false) ==
            "abc<|eot_id|>",
        "BPE V2 decode round trip"
    );

    std::remove("build/test_bpe_v2.nmv");
}

void test_invalid_id() {
    Tokenizer tokenizer;
    tokenizer.add_token("hello");

    bool threw = false;

    try {
        tokenizer.decode({999});
    } catch (const std::out_of_range&) {
        threw = true;
    }

    check(threw, "Invalid token ID rejected");
}

void test_bytelevel_gpt2_v3() {
    Tokenizer tokenizer;
    tokenizer.enable_byte_level_fallback();

    const std::string text = "Halo, dunia! 123";
    auto ids = tokenizer.encode(text);

    check(
        tokenizer.is_bpe() && tokenizer.is_byte_level(),
        "GPT-2 ByteLevel mode enabled"
    );

    check(
        tokenizer.decode(ids) == text,
        "GPT-2 ByteLevel UTF-8 round trip"
    );

    const auto& alphabet = std::vector<std::string>{
        "\xC4\xA0", "a", "b"
    };

    check(
        tokenizer.contains(alphabet[0]) &&
        tokenizer.contains(alphabet[1]) &&
        tokenizer.contains(alphabet[2]),
        "GPT-2 ByteLevel alphabet symbols exist"
    );

    check(
        tokenizer.save_bpe("build/test_bytelevel_v3.nmv"),
        "ByteLevel V3 save"
    );

    {
        std::ifstream input("build/test_bytelevel_v3.nmv");
        std::string header;
        std::getline(input, header);

        check(
            header == "GEMIND_TOKENIZER_3",
            "ByteLevel V3 format header"
        );
    }

    Tokenizer loaded;

    check(
        loaded.load("build/test_bytelevel_v3.nmv"),
        "ByteLevel V3 load"
    );

    check(
        loaded.is_bpe() && loaded.is_byte_level(),
        "ByteLevel mode restored after load"
    );

    auto loaded_ids = loaded.encode(text);

    check(
        loaded_ids == ids,
        "ByteLevel token IDs preserved after load"
    );

    check(
        loaded.decode(loaded_ids) == text,
        "ByteLevel V3 decode round trip"
    );

    std::remove("build/test_bytelevel_v3.nmv");
}

void test_llama3_pretokenizer_v3() {
    auto make_tokenizer = [](bool llama3) {
        Tokenizer tokenizer;

        tokenizer.add_token("c1");
        tokenizer.enable_byte_level_fallback();
        tokenizer.add_bpe_merge("c", "1");

        if (llama3) {
            tokenizer.enable_llama3_pretokenizer();
        }

        return tokenizer;
    };

    Tokenizer plain = make_tokenizer(false);
    Tokenizer llama = make_tokenizer(true);

    const int cross_boundary_id = [&]() {
        for (size_t i = 0; i < llama.vocab_size(); ++i) {
            if (llama.token(static_cast<int>(i)) == "c1") {
                return static_cast<int>(i);
            }
        }
        return -1;
    }();

    const auto plain_ids = plain.encode("abc123");

    check(
        std::find(plain_ids.begin(), plain_ids.end(),
                  cross_boundary_id) != plain_ids.end(),
        "Control BPE can merge across letter-number boundary"
    );

    const auto llama_ids = llama.encode("abc123");

    check(
        llama.is_byte_level() &&
        llama.is_bpe() &&
        llama.is_llama3_pretokenizer(),
        "Llama 3 pretokenizer mode enabled"
    );

    check(
        std::find(llama_ids.begin(), llama_ids.end(),
                  cross_boundary_id) == llama_ids.end(),
        "Llama 3 pretokenizer blocks cross-boundary BPE merge"
    );

    const std::vector<std::string> samples = {
        "Hello world",
        "We're testing contractions; it's working.",
        "abc123 4567 89",
        "Punctuation: !?.,;()[]{}",
        "Baris pertama\nBaris kedua",
        "Halo Indonesia",
        "café déjà vu",
        "日本語のテスト",
        "Angka 2026 dan teks UTF-8: café 日本語!"
    };

    bool round_trip = true;

    for (const auto& sample : samples) {
        const auto ids = llama.encode(sample);

        if (llama.decode(ids) != sample) {
            round_trip = false;
            break;
        }
    }

    check(
        round_trip,
        "Llama 3 pretokenizer Unicode and text round trips"
    );

    const std::string save_path =
        "build/test_llama3_pretokenizer_v3.nmv";

    check(
        llama.save_bpe(save_path),
        "Llama 3 V3 save"
    );

    {
        std::ifstream input(save_path);
        std::string header;
        std::getline(input, header);

        check(
            header == "GEMIND_TOKENIZER_3",
            "Llama 3 uses V3 format"
        );

        int bos = -1;
        int eos = -1;
        int unk = -1;
        size_t vocab_count = 0;

        bool flags_ok = false;

        if (input >> bos >> eos >> unk >> vocab_count) {
            std::string line;
            std::getline(input, line);

            for (size_t i = 0; i < vocab_count; ++i) {
                if (!std::getline(input, line)) break;
            }

            int flags = 0;
            if (input >> flags) {
                flags_ok = flags == 3;
            }
        }

        check(
            flags_ok,
            "V3 flag 3 identifies ByteLevel plus Llama 3"
        );
    }

    Tokenizer loaded;

    check(
        loaded.load(save_path),
        "Llama 3 V3 load"
    );

    check(
        loaded.is_byte_level() &&
        loaded.is_bpe() &&
        loaded.is_llama3_pretokenizer(),
        "Llama 3 mode restored after load"
    );

    check(
        loaded.encode("abc123") == llama_ids,
        "Llama 3 token IDs preserved after load"
    );

    bool loaded_round_trip = true;

    for (const auto& sample : samples) {
        if (loaded.decode(loaded.encode(sample)) != sample) {
            loaded_round_trip = false;
            break;
        }
    }

    check(
        loaded_round_trip,
        "Loaded Llama 3 tokenizer round trips"
    );

    std::remove(save_path.c_str());
}

int main() {
    std::cout << "NanoMind Tokenizer Tests\n";
    std::cout << "========================\n";

    test_basic_encoding();
    test_longest_match();
    test_special_tokens();
    test_chat_special_tokens();
    test_utf8();
    test_save_load();
    test_bpe_core_and_v2();
    test_bytelevel_gpt2_v3();
    test_llama3_pretokenizer_v3();
    test_invalid_id();

    std::cout << "\n========================\n";
    std::cout << "Passed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

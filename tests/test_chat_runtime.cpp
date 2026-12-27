#include "chat_runtime.h"

#include <iostream>
#include <string>
#include <vector>

using namespace nm;

static int passed = 0;
static int failed = 0;

void check(bool condition, const std::string& name) {
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++failed;
        std::cout << "[FAIL] " << name << "\n";
    }
}

Tokenizer make_tokenizer() {
    Tokenizer tokenizer;

    tokenizer.add_special_token("<bos>");
    tokenizer.add_special_token("<eos>");

    tokenizer.set_bos_token("<bos>");
    tokenizer.set_eos_token("<eos>");

    tokenizer.add_token("hello");
    tokenizer.add_token(" world");
    tokenizer.add_token("test");
    tokenizer.add_token(" answer");

    return tokenizer;
}

int main() {
    std::cout << "NanoMind Chat Runtime Tests\n";

    // 1. Runtime siap jika tokenizer dan callback tersedia.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        check(runtime.ready(), "Runtime initializes correctly");
    }

    // 2. Runtime tidak siap jika callback kosong.
    {
        Tokenizer tokenizer = make_tokenizer();

        ChatRuntime runtime(tokenizer, ModelForward{});

        check(!runtime.ready(), "Empty model callback is rejected");
    }

    // 3. Prompt dikodekan dan callback menerima konteks.
    {
        Tokenizer tokenizer = make_tokenizer();

        const int bos = tokenizer.bos_id();
        const int hello = 2;

        bool context_ok = false;

        ModelForward forward = [&](
            const std::vector<int>& context,
            std::vector<float>& logits
        ) {
            context_ok =
                context.size() == 2 &&
                context[0] == bos &&
                context[1] == hello;

            logits.assign(tokenizer.vocab_size(), 0.0f);
            logits[3] = 10.0f;

            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 1;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() && context_ok,
            "Prompt is encoded and passed to model"
        );
    }

    // 4. Token hasil diubah kembali menjadi teks.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            logits[3] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 1;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() &&
            result.text == " world",
            "Generated tokens are decoded into text"
        );
    }

    // 5. BOS dapat dinonaktifkan.
    {
        Tokenizer tokenizer = make_tokenizer();

        bool bos_absent = false;

        ModelForward forward = [&](
            const std::vector<int>& context,
            std::vector<float>& logits
        ) {
            bos_absent =
                !context.empty() &&
                context[0] == 2;

            logits.assign(tokenizer.vocab_size(), 0.0f);
            logits[3] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.add_bos = false;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 1;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() && bos_absent,
            "BOS can be disabled"
        );
    }

    // 6. EOS menghentikan generation.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [&](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(tokenizer.vocab_size(), 0.0f);
            logits[tokenizer.eos_id()] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.eos_token_id = tokenizer.eos_id();
        options.generation.max_new_tokens = 10;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() &&
            result.stopped_by_eos &&
            result.generated_count == 0 &&
            result.text.empty(),
            "EOS stops chat generation"
        );
    }

    // 7. Batas token dihormati.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            logits[3] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 2;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() &&
            result.generated_count == 2 &&
            result.generated_tokens.size() == 2,
            "Chat respects maximum generation length"
        );
    }

    // 8. Input kosong ditolak.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        const ChatResult result = runtime.reply("");

        check(
            !result.success(),
            "Empty user input is rejected"
        );
    }

    // 9. Callback gagal dilaporkan.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>&
        ) {
            return false;
        };

        ChatRuntime runtime(tokenizer, forward);

        const ChatResult result = runtime.reply("hello");

        check(
            !result.success(),
            "Model forward failure is reported"
        );
    }

    // 10. Ukuran logits yang salah ditolak.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {1.0f, 2.0f};
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        const ChatResult result = runtime.reply("hello");

        check(
            !result.success(),
            "Incorrect model logits size is rejected"
        );
    }

    // 11. Token hasil generation tersedia.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            logits[4] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 1;

        const ChatResult result = runtime.reply("hello", options);

        check(
            result.success() &&
            result.generated_tokens.size() == 1 &&
            result.generated_tokens[0] == 4,
            "Generated token IDs are returned"
        );
    }

    // 12. Invalid generation options dilaporkan.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.top_p = 0.0f;

        const ChatResult result = runtime.reply("hello", options);

        check(
            !result.success(),
            "Invalid generation options are rejected"
        );
    }


    // 13. Streaming mengirim teks kumulatif dan jumlah token.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            logits[3] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 2;

        std::vector<std::string> received_text;
        std::vector<size_t> received_counts;

        const ChatResult result = runtime.reply_streaming(
            "hello",
            [&](const std::string& text, size_t count) {
                received_text.push_back(text);
                received_counts.push_back(count);
                return true;
            },
            options
        );

        check(
            result.success() &&
            received_text.size() == 2 &&
            received_text[0] == " world" &&
            received_text[1] == " world world" &&
            received_counts[0] == 1 &&
            received_counts[1] == 2 &&
            result.generated_count == 2,
            "Streaming sends cumulative text and token counts"
        );
    }

    // 14. Callback false menghentikan streaming.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            logits[3] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.max_new_tokens = 5;

        size_t callback_count = 0;

        const ChatResult result = runtime.reply_streaming(
            "hello",
            [&](const std::string&, size_t) {
                ++callback_count;
                return callback_count < 2;
            },
            options
        );

        check(
            result.success() &&
            result.stopped_by_callback &&
            callback_count == 2 &&
            result.generated_count == 2 &&
            result.generated_tokens.size() == 2,
            "Streaming stops when callback returns false"
        );
    }

    // 15. Callback kosong ditolak.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(6, 0.0f);
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        const ChatResult result = runtime.reply_streaming(
            "hello",
            ChatStreamCallback{}
        );

        check(
            !result.success() &&
            result.error == "Chat callback is not set",
            "Empty streaming callback is rejected"
        );
    }

    // 16. EOS tidak memanggil callback streaming.
    {
        Tokenizer tokenizer = make_tokenizer();

        ModelForward forward = [&](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits.assign(tokenizer.vocab_size(), 0.0f);
            logits[tokenizer.eos_id()] = 10.0f;
            return true;
        };

        ChatRuntime runtime(tokenizer, forward);

        ChatOptions options;
        options.generation.do_sample = false;
        options.generation.eos_token_id = tokenizer.eos_id();
        options.generation.max_new_tokens = 5;

        size_t callback_count = 0;

        const ChatResult result = runtime.reply_streaming(
            "hello",
            [&](const std::string&, size_t) {
                ++callback_count;
                return true;
            },
            options
        );

        check(
            result.success() &&
            result.stopped_by_eos &&
            callback_count == 0 &&
            result.generated_count == 0 &&
            result.text.empty(),
            "Streaming EOS stops without invoking callback"
        );
    }

    std::cout << "\nPassed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

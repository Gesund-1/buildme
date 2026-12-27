#include "generation.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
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

int main() {
    std::cout << "NanoMind Generation Tests\n";

    // 1. Greedy decoding.
    {
        const int token = Generation::greedy({
            0.1f, 0.5f, 2.0f, 0.3f
        });

        check(token == 2, "Greedy selects highest logit");
    }

    // 2. Greedy mengabaikan negative infinity.
    {
        const int token = Generation::greedy({
            -std::numeric_limits<float>::infinity(),
            1.0f,
            2.0f
        });

        check(token == 2, "Greedy ignores negative infinity");
    }

    // 3. Greedy pada input kosong.
    {
        check(
            Generation::greedy({}) == -1,
            "Greedy rejects empty logits"
        );
    }

    // 4. Temperature <= 0 menggunakan greedy.
    {
        GenerationOptions options;
        options.temperature = 0.0f;
        options.do_sample = true;

        const int token = Generation::sample(
            {0.1f, 3.0f, 1.0f},
            {},
            options,
            42
        );

        check(token == 1, "Zero temperature uses greedy");
    }

    // 5. Sampling dengan seed yang sama harus konsisten.
    {
        GenerationOptions options;
        options.temperature = 1.0f;

        const std::vector<float> logits = {
            1.0f, 1.5f, 2.0f, 1.2f
        };

        const int first = Generation::sample(
            logits, {}, options, 1234
        );

        const int second = Generation::sample(
            logits, {}, options, 1234
        );

        check(
            first == second,
            "Sampling is reproducible with same seed"
        );
    }

    // 6. Top-K = 1 harus memilih kandidat tertinggi.
    {
        GenerationOptions options;
        options.temperature = 1.0f;
        options.top_k = 1;

        const int token = Generation::sample(
            {1.0f, 5.0f, 2.0f},
            {},
            options,
            42
        );

        check(token == 1, "Top-K one selects highest logit");
    }

    // 7. Top-P kecil mempertahankan kandidat teratas.
    {
        GenerationOptions options;
        options.temperature = 1.0f;
        options.top_p = 0.01f;

        const int token = Generation::sample(
            {1.0f, 8.0f, 2.0f},
            {},
            options,
            42
        );

        check(token == 1, "Top-P keeps highest candidate");
    }

    // 8. Repetition penalty mengurangi peluang token sebelumnya.
    {
        GenerationOptions options;
        options.temperature = 0.0f;
        options.repetition_penalty = 2.0f;

        const int token = Generation::sample(
            {5.0f, 4.0f},
            {0},
            options,
            42
        );

        check(token == 1, "Repetition penalty changes greedy choice");
    }

    // 9. Negative logits juga diberi penalti dengan benar.
    {
        GenerationOptions options;
        options.temperature = 0.0f;
        options.repetition_penalty = 2.0f;

        const int token = Generation::sample(
            {-1.0f, -1.5f},
            {0},
            options,
            42
        );

        check(token == 1, "Repetition penalty handles negative logits");
    }

    // 10. Negative infinity tidak dipilih.
    {
        GenerationOptions options;
        options.temperature = 1.0f;

        const int token = Generation::sample(
            {
                -std::numeric_limits<float>::infinity(),
                2.0f
            },
            {},
            options,
            42
        );

        check(token == 1, "Sampling ignores negative infinity");
    }

    // 11. Invalid top-p ditolak.
    {
        GenerationOptions options;
        options.top_p = 0.0f;

        check(
            !Generation::validate_options(options),
            "Invalid top-p is rejected"
        );
    }

    // 12. Repetition penalty di bawah 1 ditolak.
    {
        GenerationOptions options;
        options.repetition_penalty = 0.5f;

        check(
            !Generation::validate_options(options),
            "Invalid repetition penalty is rejected"
        );
    }

    // 13. NaN pada logits ditolak.
    {
        GenerationOptions options;
        options.temperature = 1.0f;

        std::string error;

        const int token = Generation::sample(
            {
                1.0f,
                std::numeric_limits<float>::quiet_NaN()
            },
            {},
            options,
            42,
            &error
        );

        check(token == -1, "NaN logits are rejected");
    }

    // 14. Generation berhenti pada EOS.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.eos_token_id = 3;
        options.max_new_tokens = 10;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {0.0f, 1.0f, 2.0f, 9.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {0},
            4,
            provider,
            options
        );

        check(
            result.success() &&
            result.stopped_by_eos &&
            result.generated_tokens == 0,
            "Generation stops at EOS"
        );
    }

    // 15. Generation berhenti pada max_new_tokens.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.max_new_tokens = 3;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {0.0f, 5.0f, 1.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {0},
            3,
            provider,
            options
        );

        check(
            result.success() &&
            result.generated_tokens == 3 &&
            result.tokens.size() == 3,
            "Generation respects maximum token count"
        );
    }

    // 16. Callback menerima konteks yang terus bertambah.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.max_new_tokens = 3;

        size_t calls = 0;
        bool context_ok = true;

        LogitsProvider provider = [&](
            const std::vector<int>& context,
            std::vector<float>& logits
        ) {
            if (context.size() != 1 + calls) {
                context_ok = false;
            }

            ++calls;
            logits = {0.0f, 5.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {0},
            2,
            provider,
            options
        );

        check(
            result.success() &&
            context_ok &&
            calls == 3,
            "Provider receives growing context"
        );
    }

    // 17. Provider gagal.
    {
        GenerationOptions options;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>&
        ) {
            return false;
        };

        const GenerationResult result = Generation::generate(
            {0},
            2,
            provider,
            options
        );

        check(
            !result.success(),
            "Provider failure is reported"
        );
    }

    // 18. Ukuran logits tidak cocok.
    {
        GenerationOptions options;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {1.0f, 2.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {0},
            3,
            provider,
            options
        );

        check(
            !result.success(),
            "Incorrect logits size is rejected"
        );
    }

    // 19. Token prompt di luar vocabulary ditolak.
    {
        GenerationOptions options;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {1.0f, 2.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {5},
            2,
            provider,
            options
        );

        check(
            !result.success(),
            "Invalid prompt token is rejected"
        );
    }

    // 20. EOS di luar vocabulary ditolak.
    {
        GenerationOptions options;
        options.eos_token_id = 9;

        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {1.0f, 2.0f};
            return true;
        };

        const GenerationResult result = Generation::generate(
            {0},
            2,
            provider,
            options
        );

        check(
            !result.success(),
            "EOS outside vocabulary is rejected"
        );
    }

    // 21. Streaming mengirim setiap token secara berurutan.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.max_new_tokens = 3;

        std::vector<int> received;
        std::vector<size_t> counts;

        LogitsProvider provider = [](
            const std::vector<int>& context,
            std::vector<float>& logits
        ) {
            logits = {0.0f, 5.0f};
            return true;
        };

        TokenCallback callback = [&](int token, size_t count) {
            received.push_back(token);
            counts.push_back(count);
            return true;
        };

        const GenerationResult result = Generation::generate_streaming(
            {0}, 2, provider, callback, options
        );

        check(
            result.success() &&
            received == result.tokens &&
            received.size() == 3 &&
            counts[0] == 1 && counts[1] == 2 && counts[2] == 3,
            "Streaming callback receives tokens in order"
        );
    }

    // 22. Callback dapat menghentikan generasi.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.max_new_tokens = 10;

        size_t calls = 0;
        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {0.0f, 5.0f};
            return true;
        };

        TokenCallback callback = [&](int, size_t) {
            ++calls;
            return calls < 2;
        };

        const GenerationResult result = Generation::generate_streaming(
            {0}, 2, provider, callback, options
        );

        check(
            result.success() &&
            result.stopped_by_callback &&
            result.generated_tokens == 2 &&
            calls == 2,
            "Streaming stops when callback returns false"
        );
    }

    // 23. EOS tidak dikirim ke callback.
    {
        GenerationOptions options;
        options.do_sample = false;
        options.eos_token_id = 2;
        options.max_new_tokens = 5;

        size_t calls = 0;
        LogitsProvider provider = [](
            const std::vector<int>&,
            std::vector<float>& logits
        ) {
            logits = {0.0f, 1.0f, 9.0f};
            return true;
        };

        TokenCallback callback = [&](int, size_t) {
            ++calls;
            return true;
        };

        const GenerationResult result = Generation::generate_streaming(
            {0}, 3, provider, callback, options
        );

        check(
            result.success() &&
            result.stopped_by_eos &&
            result.tokens.empty() &&
            calls == 0,
            "Streaming does not send EOS to callback"
        );
    }

    std::cout << "\nPassed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

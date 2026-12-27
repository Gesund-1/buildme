#ifndef NANOMIND_GENERATION_H
#define NANOMIND_GENERATION_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nm {

struct GenerationOptions {
    size_t max_new_tokens = 64;

    // temperature <= 0 atau do_sample=false menggunakan greedy.
    float temperature = 0.8f;
    bool do_sample = true;

    // 0 berarti fitur dinonaktifkan.
    size_t top_k = 0;
    float top_p = 1.0f;

    // 1.0 berarti tidak ada penalti.
    float repetition_penalty = 1.0f;

    int eos_token_id = -1;
    uint32_t seed = 42;

};

struct GenerationResult {
    bool stopped_by_callback = false;
    std::vector<int> tokens;
    bool stopped_by_eos = false;
    size_t generated_tokens = 0;
    std::string error;

    bool success() const {
        return error.empty();
    }

};

// Callback menerima seluruh konteks token dan harus mengisi logits
// dengan satu nilai untuk setiap token dalam vocabulary.
using LogitsProvider = std::function<bool(
    const std::vector<int>& context,
    std::vector<float>& logits
)>;

using TokenCallback = std::function<bool(int token, size_t generated_count)>;

class Generation {
public:
    static bool validate_options(
        const GenerationOptions& options,
        std::string* error = nullptr
    );

    static int greedy(
        const std::vector<float>& logits
    );

    static int sample(
        const std::vector<float>& logits,
        const std::vector<int>& previous_tokens,
        const GenerationOptions& options,
        uint32_t seed,
        std::string* error = nullptr
    );

    static GenerationResult generate(
        const std::vector<int>& prompt,
        size_t vocab_size,
        const LogitsProvider& provider,
        const GenerationOptions& options = GenerationOptions()
    );
    static GenerationResult generate_streaming(
        const std::vector<int>& prompt,
        size_t vocab_size,
        const LogitsProvider& provider,
        const TokenCallback& callback,
        const GenerationOptions& options = GenerationOptions()
    );

};

} // namespace nm

#endif

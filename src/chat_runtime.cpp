#include "chat_runtime.h"

#include <utility>

namespace nm {

ChatRuntime::ChatRuntime(
    const Tokenizer& tokenizer,
    ModelForward model_forward
)
    : tokenizer_(tokenizer),
      model_forward_(std::move(model_forward)) {
}

bool ChatRuntime::ready() const {
    return static_cast<bool>(model_forward_) &&
           tokenizer_.vocab_size() > 0;
}

ChatResult ChatRuntime::reply(
    const std::string& user_text,
    const ChatOptions& options
) const {
    ChatResult result;

    if (!ready()) {
        result.error = "Chat runtime is not ready";
        return result;
    }

    if (user_text.empty()) {
        result.error = "User input cannot be empty";
        return result;
    }

    // 1. Encode teks pengguna menjadi token.
    result.prompt_tokens = tokenizer_.encode(
        user_text,
        options.add_bos,
        false
    );

    if (result.prompt_tokens.empty()) {
        result.error = "Tokenizer produced an empty prompt";
        return result;
    }

    // 2. Jalankan generation menggunakan forward model.
    const GenerationResult generated = Generation::generate(
        result.prompt_tokens,
        tokenizer_.vocab_size(),
        model_forward_,
        options.generation
    );

    if (!generated.success()) {
        result.error = generated.error;
        return result;
    }

    // 3. Simpan hasil token generation.
    result.generated_tokens = generated.tokens;
    result.generated_count = generated.generated_tokens;
    result.stopped_by_eos = generated.stopped_by_eos;

    // 4. Decode token menjadi teks.
    result.text = tokenizer_.decode(
        result.generated_tokens,
        true
    );

    return result;
}


ChatResult ChatRuntime::reply_streaming(
    const std::string& user_text,
    const ChatStreamCallback& callback,
    const ChatOptions& options
) const {
    ChatResult result;

    if (!ready()) {
        result.error = "Chat runtime is not ready";
        return result;
    }

    if (user_text.empty()) {
        result.error = "User input cannot be empty";
        return result;
    }

    if (!callback) {
        result.error = "Chat callback is not set";
        return result;
    }

    result.prompt_tokens = tokenizer_.encode(
        user_text,
        options.add_bos,
        false
    );

    if (result.prompt_tokens.empty()) {
        result.error = "Tokenizer produced an empty prompt";
        return result;
    }

    const GenerationResult generated = Generation::generate_streaming(
        result.prompt_tokens,
        tokenizer_.vocab_size(),
        model_forward_,
        [&](int token, size_t count) {
            result.generated_tokens.push_back(token);
            result.generated_count = count;

            result.text = tokenizer_.decode(
                result.generated_tokens,
                true
            );

            return callback(result.text, count);
        },
        options.generation
    );

    result.generated_tokens = generated.tokens;
    result.generated_count = generated.generated_tokens;
    result.text = tokenizer_.decode(
        result.generated_tokens,
        true
    );

    result.stopped_by_eos = generated.stopped_by_eos;
    result.stopped_by_callback = generated.stopped_by_callback;

    if (!generated.success()) {
        result.error = generated.error;
    }

    return result;
}

} // namespace nm

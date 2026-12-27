#ifndef NANOMIND_CHAT_RUNTIME_H
#define NANOMIND_CHAT_RUNTIME_H

#include "generation.h"
#include "tokenizer.h"

#include <functional>
#include <string>
#include <vector>

namespace nm {

// Fungsi forward model:
// input  = seluruh token konteks
// output = logits untuk token berikutnya.
using ModelForward = std::function<bool(
    const std::vector<int>& context,
    std::vector<float>& logits
)>;

using ChatStreamCallback = std::function<bool(
    const std::string& text,
    size_t generated_count
)>;


struct ChatOptions {
    GenerationOptions generation;

    // Tambahkan BOS pada prompt jika tokenizer memilikinya.
    bool add_bos = true;
};

struct ChatResult {
    std::string text;
    std::vector<int> prompt_tokens;
    std::vector<int> generated_tokens;

    bool stopped_by_eos = false;
    bool stopped_by_callback = false;
    size_t generated_count = 0;
    std::string error;

    bool success() const {
        return error.empty();
    }
};

class ChatRuntime {
public:
    ChatRuntime(
        const Tokenizer& tokenizer,
        ModelForward model_forward
    );

    ChatResult reply(
        const std::string& user_text,
        const ChatOptions& options = ChatOptions()
    ) const;

    ChatResult reply_streaming(
        const std::string& user_text,
        const ChatStreamCallback& callback,
        const ChatOptions& options = ChatOptions()
    ) const;

    bool ready() const;

private:
    const Tokenizer& tokenizer_;
    ModelForward model_forward_;
};

} // namespace nm

#endif

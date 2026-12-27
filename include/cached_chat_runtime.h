#ifndef NANOMIND_CACHED_CHAT_RUNTIME_H
#define NANOMIND_CACHED_CHAT_RUNTIME_H

#include "model_runner.h"
#include "tokenizer.h"
#include "generation.h"

#include <string>
#include <vector>

namespace nm {

struct CachedChatOptions {
    GenerationOptions generation;
    bool add_bos = true;
};

struct CachedChatResult {
    std::string text;
    std::vector<int> prompt_tokens;
    std::vector<int> generated_tokens;

    bool stopped_by_eos = false;
    size_t generated_count = 0;
    size_t total_cached_tokens = 0;
    std::string error;

    bool success() const {
        return error.empty();
    }
};

class CachedChatRuntime {
public:
    CachedChatRuntime(
        const Tokenizer& tokenizer,
        const ModelRunner& model
    );

    bool ready() const;

    CachedChatResult reply(
        const std::string& user_text,
        const CachedChatOptions& options = CachedChatOptions()
    );

    void reset();

    size_t processed_tokens() const;

    const std::vector<int>& history() const;

private:
    const Tokenizer& tokenizer_;
    const ModelRunner& model_;

    ModelRunnerState state_;
    std::vector<int> history_;
    bool state_ready_;
};

} // namespace nm

#endif

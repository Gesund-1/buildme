#include "cached_chat_runtime.h"

#include <utility>

namespace nm {

CachedChatRuntime::CachedChatRuntime(
    const Tokenizer& tokenizer,
    const ModelRunner& model
)
    : tokenizer_(tokenizer),
      model_(model),
      state_(),
      history_(),
      state_ready_(false) {

    if (model_.ready()) {
        state_ready_ = model_.create_state(state_);
    }
}

bool CachedChatRuntime::ready() const {
    return model_.ready() &&
           tokenizer_.vocab_size() > 0 &&
           state_ready_ &&
           state_.initialized();
}

CachedChatResult CachedChatRuntime::reply(
    const std::string& user_text,
    const CachedChatOptions& options
) {
    CachedChatResult result;

    if (!ready()) {
        result.error = "Cached chat runtime is not ready";
        return result;
    }

    if (user_text.empty()) {
        result.error = "User input cannot be empty";
        return result;
    }

    if (!Generation::validate_options(
        options.generation,
        &result.error
    )) {
        return result;
    }

    const size_t vocab_size = tokenizer_.vocab_size();

    if (options.generation.eos_token_id >= 0 &&
        static_cast<size_t>(options.generation.eos_token_id) >= vocab_size) {
        result.error = "EOS token ID is outside vocabulary";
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

    std::vector<float> logits;

    if (!model_.forward_cached(
        result.prompt_tokens,
        state_,
        logits,
        &result.error
    )) {
        result.total_cached_tokens = state_.processed_tokens();

        if (state_.processed_tokens() == 0) {
            history_.clear();
        }

        return result;
    }

    history_.insert(
        history_.end(),
        result.prompt_tokens.begin(),
        result.prompt_tokens.end()
    );

    if (logits.size() != vocab_size) {
        result.error = "Model logits size does not match vocabulary";
        result.total_cached_tokens = state_.processed_tokens();
        return result;
    }

    for (size_t step = 0;
         step < options.generation.max_new_tokens;
         ++step) {

        std::string sample_error;

        const int next_token = Generation::sample(
            logits,
            history_,
            options.generation,
            options.generation.seed +
                static_cast<uint32_t>(step),
            &sample_error
        );

        if (next_token < 0) {
            result.error = sample_error.empty()
                ? "Token sampling failed"
                : sample_error;
            break;
        }

        if (static_cast<size_t>(next_token) >= vocab_size) {
            result.error = "Generated token is outside vocabulary";
            break;
        }

        if (next_token == options.generation.eos_token_id) {
            result.stopped_by_eos = true;
            break;
        }

        result.generated_tokens.push_back(next_token);
        ++result.generated_count;

        std::vector<float> next_logits;

        if (!model_.forward_cached(
            std::vector<int>{next_token},
            state_,
            next_logits,
            &result.error
        )) {
            break;
        }

        history_.push_back(next_token);

        if (next_logits.size() != vocab_size) {
            result.error =
                "Incremental logits size does not match vocabulary";
            break;
        }

        logits = std::move(next_logits);
    }

    // Pastikan history dan KV cache selalu sinkron.
    const size_t cached_tokens = state_.processed_tokens();

    if (cached_tokens == 0) {
        history_.clear();
    } else if (history_.size() != cached_tokens) {
        state_.reset();
        history_.clear();

        if (result.error.empty()) {
            result.error =
                "Chat history and KV cache became inconsistent";
        }
    }

    result.text = tokenizer_.decode(
        result.generated_tokens,
        true
    );

    result.total_cached_tokens = state_.processed_tokens();

    return result;
}

void CachedChatRuntime::reset() {
    if (state_ready_) {
        state_.reset();
    }

    history_.clear();
}

size_t CachedChatRuntime::processed_tokens() const {
    return state_ready_
        ? state_.processed_tokens()
        : 0;
}

const std::vector<int>& CachedChatRuntime::history() const {
    return history_;
}

} // namespace nm

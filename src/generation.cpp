#include "generation.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <unordered_set>
#include <utility>

namespace nm {
namespace {

struct Candidate {
    int token;
    float logit;
    double probability;
};

bool set_error(std::string* error, const std::string& message) {
    if (error) {
        *error = message;
    }
    return false;
}

bool prepare_candidates(
    const std::vector<float>& logits,
    const std::vector<int>& previous_tokens,
    const GenerationOptions& options,
    std::vector<Candidate>& candidates,
    std::string* error
) {
    if (logits.empty()) {
        return set_error(error, "Logits cannot be empty");
    }

    std::unordered_set<int> repeated;
    for (int token : previous_tokens) {
        if (token >= 0 &&
            static_cast<size_t>(token) < logits.size()) {
            repeated.insert(token);
        }
    }

    candidates.clear();
    candidates.reserve(logits.size());

    for (size_t i = 0; i < logits.size(); ++i) {
        float value = logits[i];

        if (std::isnan(value) ||
            value == std::numeric_limits<float>::infinity()) {
            return set_error(error, "Logits contain NaN or positive infinity");
        }

        // Negative infinity berarti token tidak boleh dipilih.
        if (value == -std::numeric_limits<float>::infinity()) {
            continue;
        }

        if (repeated.count(static_cast<int>(i)) != 0 &&
            options.repetition_penalty != 1.0f) {
            if (value < 0.0f) {
                value *= options.repetition_penalty;
            } else {
                value /= options.repetition_penalty;
            }
        }

        candidates.push_back({
            static_cast<int>(i),
            value,
            0.0
        });
    }

    if (candidates.empty()) {
        return set_error(error, "No selectable token remains");
    }

    return true;
}

void sort_candidates(std::vector<Candidate>& candidates) {
    std::sort(
        candidates.begin(),
        candidates.end(),
        [](const Candidate& a, const Candidate& b) {
            if (a.logit == b.logit) {
                return a.token < b.token;
            }
            return a.logit > b.logit;
        }
    );
}

bool calculate_probabilities(
    std::vector<Candidate>& candidates,
    float temperature,
    std::string* error
) {
    if (candidates.empty()) {
        return set_error(error, "No candidates available");
    }

    const double max_logit = candidates.front().logit;
    double total = 0.0;

    for (Candidate& candidate : candidates) {
        const double scaled =
            (static_cast<double>(candidate.logit) - max_logit) /
            static_cast<double>(temperature);

        candidate.probability = std::exp(scaled);
        total += candidate.probability;
    }

    if (!std::isfinite(total) || total <= 0.0) {
        return set_error(error, "Probability calculation failed");
    }

    for (Candidate& candidate : candidates) {
        candidate.probability /= total;
    }

    return true;
}

int draw_candidate(
    const std::vector<Candidate>& candidates,
    uint32_t seed,
    std::string* error
) {
    if (candidates.empty()) {
        set_error(error, "Cannot sample empty candidate list");
        return -1;
    }

    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> distribution(0.0, 1.0);

    const double random_value = distribution(rng);
    double cumulative = 0.0;

    for (const Candidate& candidate : candidates) {
        cumulative += candidate.probability;

        if (random_value <= cumulative) {
            return candidate.token;
        }
    }

    return candidates.back().token;
}

} // namespace

bool Generation::validate_options(
    const GenerationOptions& options,
    std::string* error
) {
    if (!std::isfinite(options.temperature)) {
        return set_error(error, "Temperature must be finite");
    }

    if (!std::isfinite(options.top_p) ||
        options.top_p <= 0.0f ||
        options.top_p > 1.0f) {
        return set_error(error, "top_p must be in range (0, 1]");
    }

    if (!std::isfinite(options.repetition_penalty) ||
        options.repetition_penalty < 1.0f) {
        return set_error(error, "Repetition penalty must be >= 1.0");
    }

    if (options.eos_token_id < -1) {
        return set_error(error, "Invalid EOS token ID");
    }

    return true;
}

int Generation::greedy(const std::vector<float>& logits) {
    if (logits.empty()) {
        return -1;
    }

    int best_token = -1;
    float best_value = -std::numeric_limits<float>::infinity();

    for (size_t i = 0; i < logits.size(); ++i) {
        const float value = logits[i];

        if (!std::isfinite(value)) {
            continue;
        }

        if (best_token < 0 || value > best_value) {
            best_value = value;
            best_token = static_cast<int>(i);
        }
    }

    return best_token;
}

int Generation::sample(
    const std::vector<float>& logits,
    const std::vector<int>& previous_tokens,
    const GenerationOptions& options,
    uint32_t seed,
    std::string* error
) {
    if (!validate_options(options, error)) {
        return -1;
    }

    if (logits.empty()) {
        set_error(error, "Logits cannot be empty");
        return -1;
    }

    std::vector<Candidate> candidates;

    if (!prepare_candidates(
        logits,
        previous_tokens,
        options,
        candidates,
        error
    )) {
        return -1;
    }

    if (!options.do_sample || options.temperature <= 0.0f) {
        sort_candidates(candidates);
        return candidates.front().token;
    }

    sort_candidates(candidates);

    // Top-K: pertahankan hanya K kandidat dengan logit tertinggi.
    if (options.top_k > 0 &&
        candidates.size() > options.top_k) {
        candidates.resize(options.top_k);
    }

    if (!calculate_probabilities(
        candidates,
        options.temperature,
        error
    )) {
        return -1;
    }

    // Top-P: pertahankan kandidat sampai probabilitas kumulatif
    // mencapai atau melewati nilai top_p.
    if (options.top_p < 1.0f && candidates.size() > 1) {
        double cumulative = 0.0;
        size_t keep_count = 0;

        for (const Candidate& candidate : candidates) {
            cumulative += candidate.probability;
            ++keep_count;

            if (cumulative >= options.top_p) {
                break;
            }
        }

        if (keep_count == 0) {
            keep_count = 1;
        }

        candidates.resize(keep_count);

        // Normalisasi ulang setelah pemotongan top-p.
        double total = 0.0;
        for (const Candidate& candidate : candidates) {
            total += candidate.probability;
        }

        if (total <= 0.0 || !std::isfinite(total)) {
            set_error(error, "Top-P normalization failed");
            return -1;
        }

        for (Candidate& candidate : candidates) {
            candidate.probability /= total;
        }
    }

    return draw_candidate(candidates, seed, error);
}

GenerationResult Generation::generate(
    const std::vector<int>& prompt,
    size_t vocab_size,
    const LogitsProvider& provider,
    const GenerationOptions& options
) {
    GenerationResult result;

    if (!validate_options(options, &result.error)) {
        return result;
    }

    if (vocab_size == 0) {
        result.error = "Vocabulary size cannot be zero";
        return result;
    }

    if (!provider) {
        result.error = "Logits provider is not set";
        return result;
    }

    if (options.eos_token_id >= 0 &&
        static_cast<size_t>(options.eos_token_id) >= vocab_size) {
        result.error = "EOS token ID is outside vocabulary";
        return result;
    }

    for (int token : prompt) {
        if (token < 0 || static_cast<size_t>(token) >= vocab_size) {
            result.error = "Prompt contains token outside vocabulary";
            return result;
        }
    }

    std::vector<int> context = prompt;

    for (size_t step = 0; step < options.max_new_tokens; ++step) {
        std::vector<float> logits;

        if (!provider(context, logits)) {
            result.error = "Logits provider failed";
            return result;
        }

        if (logits.size() != vocab_size) {
            result.error = "Logits size does not match vocabulary size";
            return result;
        }

        std::string sample_error;

        const int next_token = sample(
            logits,
            context,
            options,
            options.seed + static_cast<uint32_t>(step),
            &sample_error
        );

        if (next_token < 0) {
            result.error = sample_error.empty()
                ? "Token sampling failed"
                : sample_error;
            return result;
        }

        if (next_token == options.eos_token_id) {
            result.stopped_by_eos = true;
            break;
        }

        result.tokens.push_back(next_token);
        context.push_back(next_token);
        ++result.generated_tokens;
    }

    return result;
}


GenerationResult Generation::generate_streaming(
    const std::vector<int>& prompt,
    size_t vocab_size,
    const LogitsProvider& provider,
    const TokenCallback& callback,
    const GenerationOptions& options
) {
    GenerationResult result;

    if (!validate_options(options, &result.error)) {
        return result;
    }

    if (vocab_size == 0) {
        result.error = "Vocabulary size cannot be zero";
        return result;
    }

    if (!provider) {
        result.error = "Logits provider is not set";
        return result;
    }

    if (!callback) {
        result.error = "Token callback is not set";
        return result;
    }

    if (options.eos_token_id >= 0 &&
        static_cast<size_t>(options.eos_token_id) >= vocab_size) {
        result.error = "EOS token ID is outside vocabulary";
        return result;
    }

    for (int token : prompt) {
        if (token < 0 || static_cast<size_t>(token) >= vocab_size) {
            result.error = "Prompt contains token outside vocabulary";
            return result;
        }
    }

    std::vector<int> context = prompt;

    for (size_t step = 0; step < options.max_new_tokens; ++step) {
        std::vector<float> logits;

        if (!provider(context, logits)) {
            result.error = "Logits provider failed";
            return result;
        }

        if (logits.size() != vocab_size) {
            result.error = "Logits size does not match vocabulary size";
            return result;
        }

        std::string sample_error;

        const int next_token = sample(
            logits,
            context,
            options,
            options.seed + static_cast<uint32_t>(step),
            &sample_error
        );

        if (next_token < 0) {
            result.error = sample_error.empty()
                ? "Token sampling failed"
                : sample_error;
            return result;
        }

        if (next_token == options.eos_token_id) {
            result.stopped_by_eos = true;
            break;
        }

        result.tokens.push_back(next_token);
        context.push_back(next_token);
        ++result.generated_tokens;

        if (!callback(next_token, result.generated_tokens)) {
            result.stopped_by_callback = true;
            break;
        }
    }

    return result;
}

} // namespace nm

#include "model_runner.h"
#include "gemind_model_loader.h"
#include "tokenizer.h"
#include "chat_template.h"
#include "generation.h"
#include "cli_commands.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool has_suffix(
    const std::string& value,
    const std::string& suffix
) {
    return value.size() >= suffix.size() &&
        value.compare(
            value.size() - suffix.size(),
            suffix.size(),
            suffix
        ) == 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 2 && argc != 3) {
        std::cerr
            << "Usage:\n"
            << "  gemind <model.gemind>\n"
            << "  gemind <model-file> <tokenizer-file>\n";
        return 1;
    }

    try {
        const std::string model_path = argv[1];
        const bool single_file = (argc == 2);

        nm::ModelRunner model;
        nm::Tokenizer tokenizer;

        std::string error;

        std::cout << "GeMind 0.7.0\n";

        bool loaded = false;

        if (single_file) {
            if (!has_suffix(model_path, ".gemind")) {
                std::cerr
                    << "Single-file mode requires a .gemind package\n";
                return 1;
            }

            std::cout << "Loading GEMIND package...\n";

            loaded = nm::GemindModelLoader::load(
                model_path,
                model,
                tokenizer,
                &error
            );

            if (!loaded) {
                std::cerr
                    << "GEMIND package load failed: "
                    << error << '\n';
                return 1;
            }
        } else {
            const std::string tokenizer_path = argv[2];

            std::cout << "Loading model...\n";

            if (has_suffix(model_path, ".nmqm")) {
                loaded = model.load_quantized(model_path, &error);
            } else {
                loaded = model.load(model_path, &error);
            }

            if (!loaded) {
                std::cerr
                    << "Model load failed: "
                    << error << '\n';
                return 1;
            }

            std::cout << "Loading tokenizer...\n";

            if (!tokenizer.load(tokenizer_path)) {
                std::cerr << "Tokenizer load failed\n";
                return 1;
            }
        }

        if (!model.ready()) {
            std::cerr << "Model is not ready\n";
            return 1;
        }

        const nm::ModelConfig& config = model.config();

        if (tokenizer.vocab_size() != config.vocab_size) {
            std::cerr
                << "Vocabulary mismatch\n"
                << "Model: " << config.vocab_size << '\n'
                << "Tokenizer: " << tokenizer.vocab_size() << '\n';
            return 1;
        }

        if (config.context_length == 0) {
            std::cerr << "Invalid model context length\n";
            return 1;
        }

        nm::ChatTemplate chat_template;

        const nm::ChatMessage system_message{
            "system",
            "Kamu adalah GeMind, asisten AI yang membantu pengguna. "
            "Jawab dengan jelas, relevan, dan gunakan bahasa yang sama "
            "dengan pengguna."
        };

        bool use_system_prompt = false;

        try {
            if (tokenizer.contains("<|system|>")) {
                const std::string system_text =
                    system_message.content;

                tokenizer.encode(
                    chat_template.config().system_prefix +
                    system_text +
                    chat_template.config().message_suffix
                );

                use_system_prompt = true;
            }
        } catch (const std::exception&) {
            use_system_prompt = false;
        }

        std::vector<nm::ChatMessage> messages;

        if (use_system_prompt) {
            messages.push_back(system_message);
        }

        nm::GenerationOptions generation_options;
        generation_options.max_new_tokens = 64;
        generation_options.temperature = 0.8f;
        generation_options.do_sample = true;
        generation_options.top_k = 40;
        generation_options.top_p = 0.9f;
        generation_options.repetition_penalty = 1.1f;
        generation_options.eos_token_id = tokenizer.eos_id();

        std::cout
            << "\nModel loaded successfully\n"
            << "Vocabulary: " << config.vocab_size << '\n'
            << "Context length: " << config.context_length << '\n'
            << "Hidden size: " << config.hidden_size << '\n'
            << "Layers: " << config.num_layers << '\n'
            << "Type: " << model.model_type()
            << "\n\n";

        nm::cli::print_help();

        std::string user_text;

        while (true) {
            std::cout << "You: ";

            if (!std::getline(std::cin, user_text)) {
                break;
            }

            if (user_text.empty()) {
                continue;
            }

            if (user_text == "/exit") {
                break;
            }

            if (user_text == "/help") {
                nm::cli::print_help();
                continue;
            }

            if (user_text == "/reset") {
                messages.clear();

                if (use_system_prompt) {
                    messages.push_back(system_message);
                }

                std::cout << "Conversation history cleared.\n";
                continue;
            }

            if (nm::cli::handle_setting_command(
                    user_text,
                    generation_options,
                    config.vocab_size
                )) {
                continue;
            }

            if (user_text[0] == '/') {
                std::cout << "Unknown command: " << user_text << '\n';
                std::cout << "Type /help to see available commands.\n";
                continue;
            }

            messages.push_back({"user", user_text});

            nm::ChatTemplateResult formatted =
                chat_template.format_prompt(messages);

            if (!formatted.success()) {
                std::cerr
                    << "Prompt formatting failed: "
                    << formatted.error << '\n';
                messages.pop_back();
                continue;
            }

            std::vector<int> prompt_tokens;

            try {
                prompt_tokens = tokenizer.encode(
                    formatted.prompt,
                    true,
                    false
                );
            } catch (const std::exception& exception) {
                std::cerr
                    << "Tokenization failed: "
                    << exception.what() << '\n';
                messages.pop_back();
                continue;
            }

            if (prompt_tokens.empty() ||
                prompt_tokens.size() >= config.context_length) {
                std::cerr
                    << "Prompt exceeds model context capacity.\n";
                messages.pop_back();
                continue;
            }

            nm::GenerationOptions options = generation_options;

            const size_t available =
                config.context_length - prompt_tokens.size();

            options.max_new_tokens = std::min(
                options.max_new_tokens,
                available
            );

            std::vector<int> generated_tokens;

            std::string displayed_text;

            std::cout << "GeMind: " << std::flush;

            nm::ModelRunnerState cache_state;

            if (!model.create_state(cache_state, &error)) {
                std::cerr << "KV cache initialization failed: "
                          << error << '\n';
                messages.pop_back();
                continue;
            }

            size_t cached_tokens = 0;

            nm::LogitsProvider provider =
                [&model, &cache_state, &cached_tokens](
                    const std::vector<int>& context,
                    std::vector<float>& logits
                ) {
                    if (context.size() <= cached_tokens) {
                        return false;
                    }

                    std::vector<int> new_tokens(
                        context.begin() + cached_tokens,
                        context.end()
                    );

                    if (!model.forward_cached(
                            new_tokens, cache_state, logits)) {
                        return false;
                    }

                    cached_tokens = context.size();
                    return true;
                };

            nm::TokenCallback callback =
                [&tokenizer, &generated_tokens, &displayed_text](
                    int token,
                    size_t
                ) {
                    generated_tokens.push_back(token);

                    std::string decoded = tokenizer.decode(
                        generated_tokens,
                        true
                    );

                    if (decoded.size() >= displayed_text.size() &&
                        decoded.compare(
                            0,
                            displayed_text.size(),
                            displayed_text
                        ) == 0) {

                        std::cout
                            << decoded.substr(displayed_text.size())
                            << std::flush;

                        displayed_text = decoded;
                    }

                    return true;
                };

            nm::GenerationResult result =
                nm::Generation::generate_streaming(
                    prompt_tokens,
                    config.vocab_size,
                    provider,
                    callback,
                    options
                );

            std::cout << '\n';

            if (!result.success()) {
                std::cerr
                    << "Generation failed: "
                    << result.error << '\n';

                messages.pop_back();
                continue;
            }

            std::string answer = tokenizer.decode(
                result.tokens,
                true
            );

            if (!answer.empty()) {
                messages.push_back({
                    "assistant",
                    answer
                });
            }

            std::cout
                << "[Generated "
                << result.generated_tokens
                << " tokens";

            if (result.stopped_by_eos) {
                std::cout << ", EOS";
            }

            std::cout << "]\n\n";
        }

        std::cout << "GeMind closed.\n";

    } catch (const std::exception& exception) {
        std::cerr
            << "Fatal error: "
            << exception.what() << '\n';
        return 1;
    }

    return 0;
}

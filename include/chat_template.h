#ifndef NANOMIND_CHAT_TEMPLATE_H
#define NANOMIND_CHAT_TEMPLATE_H

#include <string>
#include <vector>

namespace nm {

struct ChatMessage {
    std::string role;
    std::string content;
};

struct ChatTemplateConfig {
    std::string system_prefix = "<|system|>\n";
    std::string user_prefix = "<|user|>\n";
    std::string assistant_prefix = "<|assistant|>\n";

    std::string message_suffix = "\n";
    std::string assistant_suffix = "<|assistant|>\n";

    bool add_assistant_suffix = true;
};

struct ChatTemplateResult {
    std::string prompt;
    std::string error;

    bool success() const {
        return error.empty();
    }
};

class ChatTemplate {
public:
    ChatTemplate();

    explicit ChatTemplate(
        const ChatTemplateConfig& config
    );

    ChatTemplateResult format(
        const std::vector<ChatMessage>& messages
    ) const;

    ChatTemplateResult format_prompt(
        const std::vector<ChatMessage>& messages
    ) const;

    bool set_config(
        const ChatTemplateConfig& config
    );

    const ChatTemplateConfig& config() const;

private:
    ChatTemplateConfig config_;

    bool valid_role(const std::string& role) const;
    const std::string* role_prefix(
        const std::string& role
    ) const;
};

} // namespace nm

#endif

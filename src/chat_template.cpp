#include "chat_template.h"

namespace nm {

ChatTemplate::ChatTemplate()
    : config_() {
}

ChatTemplate::ChatTemplate(
    const ChatTemplateConfig& config
)
    : config_(config) {
}

bool ChatTemplate::valid_role(
    const std::string& role
) const {
    return role == "system" ||
           role == "user" ||
           role == "assistant";
}

const std::string* ChatTemplate::role_prefix(
    const std::string& role
) const {
    if (role == "system") {
        return &config_.system_prefix;
    }

    if (role == "user") {
        return &config_.user_prefix;
    }

    if (role == "assistant") {
        return &config_.assistant_prefix;
    }

    return nullptr;
}

ChatTemplateResult ChatTemplate::format(
    const std::vector<ChatMessage>& messages
) const {
    ChatTemplateResult result;

    if (messages.empty()) {
        result.error = "Message list cannot be empty";
        return result;
    }

    for (const ChatMessage& message : messages) {
        if (!valid_role(message.role)) {
            result.error = "Unsupported message role: " +
                           message.role;
            return result;
        }

        if (message.content.empty()) {
            result.error = "Message content cannot be empty";
            return result;
        }

        const std::string* prefix =
            role_prefix(message.role);

        if (prefix == nullptr) {
            result.error = "Message prefix is unavailable";
            return result;
        }

        result.prompt += *prefix;
        result.prompt += message.content;
        result.prompt += config_.message_suffix;
    }

    return result;
}

ChatTemplateResult ChatTemplate::format_prompt(
    const std::vector<ChatMessage>& messages
) const {
    ChatTemplateResult result = format(messages);

    if (!result.success()) {
        return result;
    }

    if (config_.add_assistant_suffix) {
        result.prompt += config_.assistant_suffix;
    }

    return result;
}

bool ChatTemplate::set_config(
    const ChatTemplateConfig& config
) {
    if (config.system_prefix.empty() ||
        config.user_prefix.empty() ||
        config.assistant_prefix.empty()) {
        return false;
    }

    if (config.add_assistant_suffix &&
        config.assistant_suffix.empty()) {
        return false;
    }

    config_ = config;

    return true;
}

const ChatTemplateConfig& ChatTemplate::config() const {
    return config_;
}

} // namespace nm

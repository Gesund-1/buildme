#include "chat_template.h"

#include <iostream>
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
    std::cout << "NanoMind Chat Template Tests\n";
    std::cout << "============================\n";

    ChatTemplate chat_template;

    std::vector<ChatMessage> messages = {
        {"system", "You are NanoMind."},
        {"user", "Hello"},
        {"assistant", "Hi there."}
    };

    // 1. Default template.
    check(
        chat_template.format(messages).success(),
        "Default template formats messages"
    );

    const ChatTemplateResult formatted =
        chat_template.format(messages);

    check(
        formatted.prompt ==
            "<|system|>\n"
            "You are NanoMind.\n"
            "<|user|>\n"
            "Hello\n"
            "<|assistant|>\n"
            "Hi there.\n",
        "Default message formatting is correct"
    );

    check(
        formatted.prompt.find("<|assistant|>\n") !=
            std::string::npos,
        "Assistant role prefix is included"
    );

    check(
        formatted.prompt.find("<|user|>\n") !=
            std::string::npos,
        "User role prefix is included"
    );

    check(
        formatted.prompt.find("<|system|>\n") !=
            std::string::npos,
        "System role prefix is included"
    );

    // 2. Prompt formatting.
    const ChatTemplateResult prompt =
        chat_template.format_prompt(messages);

    check(
        prompt.success(),
        "Prompt formatting succeeds"
    );

    check(
        prompt.prompt ==
            formatted.prompt + "<|assistant|>\n",
        "Assistant suffix is appended exactly once"
    );

    // 3. Empty messages.
    const ChatTemplateResult empty =
        chat_template.format({});

    check(
        !empty.success(),
        "Empty message list is rejected"
    );

    // 4. Empty content.
    const ChatTemplateResult empty_content =
        chat_template.format({
            {"user", ""}
        });

    check(
        !empty_content.success(),
        "Empty message content is rejected"
    );

    // 5. Unsupported role.
    const ChatTemplateResult invalid_role =
        chat_template.format({
            {"developer", "Test"}
        });

    check(
        !invalid_role.success(),
        "Unsupported role is rejected"
    );

    // 6. Custom template.
    ChatTemplateConfig custom;

    custom.system_prefix = "[SYSTEM]\n";
    custom.user_prefix = "[USER]\n";
    custom.assistant_prefix = "[ASSISTANT]\n";
    custom.message_suffix = "\n\n";
    custom.assistant_suffix = "[ASSISTANT]\n";
    custom.add_assistant_suffix = true;

    check(
        chat_template.set_config(custom),
        "Custom template configuration succeeds"
    );

    const ChatTemplateResult custom_result =
        chat_template.format_prompt({
            {"user", "Hello"}
        });

    check(
        custom_result.success(),
        "Custom template formats messages"
    );

    check(
        custom_result.prompt ==
            "[USER]\nHello\n\n[ASSISTANT]\n",
        "Custom template output is correct"
    );

    // 7. Disable assistant suffix.
    custom.add_assistant_suffix = false;

    check(
        chat_template.set_config(custom),
        "Assistant suffix can be disabled"
    );

    const ChatTemplateResult no_suffix =
        chat_template.format_prompt({
            {"user", "Hello"}
        });

    check(
        no_suffix.prompt == "[USER]\nHello\n\n",
        "Disabled assistant suffix is omitted"
    );

    // 8. Invalid configuration.
    ChatTemplateConfig invalid_config = custom;
    invalid_config.user_prefix.clear();

    check(
        !chat_template.set_config(invalid_config),
        "Empty role prefix is rejected"
    );

    check(
        chat_template.config().user_prefix == "[USER]\n",
        "Invalid configuration does not replace active config"
    );

    std::cout << "\nPassed: " << passed << "\n";
    std::cout << "Failed: " << failed << "\n";

    return failed == 0 ? 0 : 1;
}

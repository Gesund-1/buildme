#ifndef NANOMIND_CHAT_SESSION_MANAGER_H
#define NANOMIND_CHAT_SESSION_MANAGER_H

#include "cached_chat_runtime.h"

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nm {

class ChatSessionManager {
public:
    ChatSessionManager(
        const Tokenizer& tokenizer,
        const ModelRunner& model
    );

    bool ready() const;

    std::string create_session();

    bool remove_session(const std::string& session_id);

    bool reset_session(const std::string& session_id);

    CachedChatResult reply(
        const std::string& session_id,
        const std::string& user_text,
        const CachedChatOptions& options = CachedChatOptions()
    );

    bool has_session(const std::string& session_id) const;

    size_t session_count() const;

    const std::vector<int>* history(
        const std::string& session_id
    ) const;

    size_t processed_tokens(
        const std::string& session_id
    ) const;

private:
    const Tokenizer& tokenizer_;
    const ModelRunner& model_;

    std::map<std::string, std::unique_ptr<CachedChatRuntime>> sessions_;

    size_t next_session_id_;
    bool ready_;
};

} // namespace nm

#endif

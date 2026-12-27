#include "chat_session_manager.h"

#include <limits>
#include <utility>

namespace nm {

ChatSessionManager::ChatSessionManager(
    const Tokenizer& tokenizer,
    const ModelRunner& model
)
    : tokenizer_(tokenizer),
      model_(model),
      next_session_id_(1),
      ready_(model.ready() && tokenizer.vocab_size() > 0) {
}

bool ChatSessionManager::ready() const {
    return ready_;
}

std::string ChatSessionManager::create_session() {
    if (!ready_) {
        return "";
    }

    if (next_session_id_ == 0 ||
        next_session_id_ == std::numeric_limits<size_t>::max()) {
        return "";
    }

    const std::string session_id =
        "session-" + std::to_string(next_session_id_);

    std::unique_ptr<CachedChatRuntime> session;

    try {
        session = std::make_unique<CachedChatRuntime>(
            tokenizer_,
            model_
        );
    } catch (...) {
        return "";
    }

    if (!session->ready()) {
        return "";
    }

    const auto inserted = sessions_.emplace(
        session_id,
        std::move(session)
    );

    if (!inserted.second) {
        return "";
    }

    ++next_session_id_;

    return session_id;
}

bool ChatSessionManager::remove_session(
    const std::string& session_id
) {
    return sessions_.erase(session_id) > 0;
}

bool ChatSessionManager::reset_session(
    const std::string& session_id
) {
    auto it = sessions_.find(session_id);

    if (it == sessions_.end()) {
        return false;
    }

    it->second->reset();

    return true;
}

CachedChatResult ChatSessionManager::reply(
    const std::string& session_id,
    const std::string& user_text,
    const CachedChatOptions& options
) {
    auto it = sessions_.find(session_id);

    if (it == sessions_.end()) {
        CachedChatResult result;
        result.error = "Chat session not found";
        return result;
    }

    return it->second->reply(user_text, options);
}

bool ChatSessionManager::has_session(
    const std::string& session_id
) const {
    return sessions_.find(session_id) != sessions_.end();
}

size_t ChatSessionManager::session_count() const {
    return sessions_.size();
}

const std::vector<int>* ChatSessionManager::history(
    const std::string& session_id
) const {
    auto it = sessions_.find(session_id);

    if (it == sessions_.end()) {
        return nullptr;
    }

    return &it->second->history();
}

size_t ChatSessionManager::processed_tokens(
    const std::string& session_id
) const {
    auto it = sessions_.find(session_id);

    if (it == sessions_.end()) {
        return 0;
    }

    return it->second->processed_tokens();
}

} // namespace nm

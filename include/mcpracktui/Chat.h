#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Chat over the LLM gateway, without any Turbo Vision dependency.
namespace mcpracktui {

// Parser of the server-sent events of /llm/v1/chat/completions.
class ChatStream {
public:
    // Takes the next piece of the body; lines may be split anywhere.
    void feed(const std::string &piece);

    const std::string &content() const { return content_; } // the answer so far
    bool reasoning() const { return reasoning_; }          // only reasoning has arrived
    bool finished() const { return finished_; }            // [DONE] or finish_reason
    const std::string &finishReason() const { return finishReason_; }
    const std::string &error() const { return error_; }    // sent inside the stream
    int promptTokens() const { return promptTokens_; }     // -1 = not sent
    int completionTokens() const { return completionTokens_; }

private:
    void line(const std::string &text);

    std::string buffer_;
    std::string content_;
    std::string finishReason_;
    std::string error_;
    bool reasoning_ = false;
    bool finished_ = false;
    int promptTokens_ = -1;
    int completionTokens_ = -1;
};

struct ChatMessage {
    std::string role; // "user" or "assistant"
    std::string content;
    bool interrupted = false;
};

struct Conversation {
    std::string id; // file name, empty until saved
    std::string title;
    std::string model;
    std::int64_t created = 0;
    std::int64_t updated = 0;
    std::vector<ChatMessage> messages;
};

nlohmann::json toJson(const Conversation &conversation);
// False when `data` is not a conversation.
bool fromJson(const nlohmann::json &data, Conversation &conversation);
// The start of the first question, on one line.
std::string chatTitle(const std::string &question);

struct ChatContext {
    nlohmann::json messages; // for the request
    std::size_t omitted = 0; // messages left out at the beginning
};

// Leaves out the oldest exchanges while the estimated size exceeds
// `maxTokens` (0 = no limit). The last question is always sent.
ChatContext requestMessages(const std::vector<ChatMessage> &messages, int maxTokens);

// ${XDG_DATA_HOME:-~/.local/share}/mcprack-tui/chats
std::string defaultChatDirectory();

// Saved conversations of one mcprack instance, one private file each.
class ChatStore {
public:
    explicit ChatStore(const std::string &instanceUrl, const std::string &base = defaultChatDirectory());

    // Sets id and times. Empty = success.
    std::string save(Conversation &conversation) const;
    // Newest first; damaged files are skipped.
    std::vector<Conversation> list() const;
    bool load(const std::string &id, Conversation &conversation) const;
    std::string remove(const std::string &id) const;

private:
    std::string path(const std::string &id) const;

    std::string base_;
    std::string directory_;
};

} // namespace mcpracktui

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
    std::string role; // "user", "assistant" or "tool" (the result of a tool call)
    std::string content;
    bool interrupted = false;
    long waitMs = -1; // how long the answer took, from sending to its end
    nlohmann::json toolCalls = nullptr; // assistant: the tools it asked for, as sent by the server
    std::string callId = {};           // tool: the call this is the result of
    std::string toolName = {};         // tool: server, tool and arguments, for reading
    std::int64_t time = 0;             // Unix time: user sent it, assistant's arrived; 0 = unknown
    long firstTextMs = -1;             // answer: from sending to its first text
};

// A named group (chat preset) of MCP servers on the mcprack instance.
struct ChatGroup {
    std::string id; // preset id as text, empty = no group
    std::string name;
    std::vector<std::string> serverNames;
    int unavailable = 0;

    bool active() const { return !id.empty(); }
};

struct Conversation {
    std::string id; // file name, empty until saved
    std::string title;
    std::string model;
    std::int64_t created = 0;
    std::int64_t updated = 0;
    std::vector<ChatMessage> messages;
    ChatGroup group; // optional: chat with the tools of this group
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
// With `withTools` (a chat with a group) tool calls and their results are sent
// too, within the limits of the chat API; a call without a result gets one.
ChatContext requestMessages(const std::vector<ChatMessage> &messages, int maxTokens, bool withTools = false);

// Roughly what the messages take of the context of a model, counted as
// requestMessages() does.
std::size_t estimateTokens(const std::vector<ChatMessage> &messages, std::size_t from, bool withTools);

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

// What the server says about the tool the model calls; null when it says
// nothing. `name` comes from the model and is never read as a JSON pointer.
nlohmann::json toolInfo(const nlohmann::json &meta, const std::string &name);

// Under what an "Always" approval of the tool is kept. Empty when the tool has
// to be approved call by call: it is destructive or unknown.
std::string toolGrantKey(const nlohmann::json &info, const std::string &name);

} // namespace mcpracktui

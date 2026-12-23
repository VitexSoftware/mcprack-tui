#include "mcpracktui/Chat.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>

#include <sys/stat.h>

namespace mcpracktui {

namespace fs = std::filesystem;

void ChatStream::feed(const std::string &piece) {
    buffer_ += piece;
    std::size_t start = 0;
    for (std::size_t end; (end = buffer_.find('\n', start)) != std::string::npos; start = end + 1) {
        std::size_t length = end - start;
        if (length > 0 && buffer_[start + length - 1] == '\r') {
            --length;
        }
        line(buffer_.substr(start, length));
    }
    buffer_.erase(0, start);
}

void ChatStream::line(const std::string &text) {
    if (text.compare(0, 5, "data:") != 0) {
        return; // blank lines, comments, other fields
    }
    const std::string data = trim(text.substr(5));
    if (data == "[DONE]") {
        finished_ = true;
        return;
    }
    const auto json = nlohmann::json::parse(data, nullptr, false);
    if (!json.is_object()) {
        return;
    }
    const auto error = jsonAt(json, "error");
    if (!error.is_null()) {
        const auto message = jsonAt(error, "message");
        error_ = sanitize(jsonToString(message.is_null() ? error : message)).substr(0, 600);
        return;
    }
    const auto usage = jsonAt(json, "usage");
    if (usage.is_object()) {
        promptTokens_ = jsonToInt(usage, "prompt_tokens", -1);
        completionTokens_ = jsonToInt(usage, "completion_tokens", -1);
    }
    const auto choices = jsonAt(json, "choices");
    if (!choices.is_array() || choices.empty()) {
        return;
    }
    const auto &choice = choices.front();
    const auto delta = jsonAt(choice, "delta");
    const auto content = jsonAt(delta, "content");
    if (content.is_string()) {
        content_ += content.get<std::string>();
    }
    if (content_.empty() && (jsonAt(delta, "reasoning_content").is_string() || jsonAt(delta, "reasoning").is_string())) {
        reasoning_ = true;
    } else if (!content_.empty()) {
        reasoning_ = false;
    }
    const auto reason = jsonAt(choice, "finish_reason");
    if (reason.is_string()) {
        finishReason_ = reason.get<std::string>();
        finished_ = true;
    }
}

nlohmann::json toJson(const Conversation &conversation) {
    nlohmann::json messages = nlohmann::json::array();
    for (const auto &m : conversation.messages) {
        nlohmann::json item = {{"role", m.role}, {"content", m.content}};
        if (m.interrupted) {
            item["interrupted"] = true;
        }
        messages.push_back(std::move(item));
    }
    return {{"title", conversation.title},
            {"model", conversation.model},
            {"created", conversation.created},
            {"updated", conversation.updated},
            {"messages", std::move(messages)}};
}

bool fromJson(const nlohmann::json &data, Conversation &conversation) {
    const auto messages = jsonAt(data, "messages");
    if (!messages.is_array()) {
        return false;
    }
    Conversation c;
    c.title = jsonToString(jsonAt(data, "title"));
    c.model = jsonToString(jsonAt(data, "model"));
    const auto time = [&data](const char *key) {
        const auto v = jsonAt(data, key);
        return v.is_number_integer() ? v.get<std::int64_t>() : 0;
    };
    c.created = time("created");
    c.updated = time("updated");
    for (const auto &item : messages) {
        const auto role = jsonAt(item, "role");
        const auto content = jsonAt(item, "content");
        if (!role.is_string() || !content.is_string() || (role != "user" && role != "assistant")) {
            return false;
        }
        c.messages.push_back({role.get<std::string>(), content.get<std::string>(), jsonToBool(item, "interrupted")});
    }
    conversation = std::move(c);
    return true;
}

std::string chatTitle(const std::string &question) {
    std::string title = trim(sanitize(question));
    constexpr std::size_t kMax = 60;
    if (title.size() > kMax) {
        std::size_t cut = kMax;
        while (cut > 0 && (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80) {
            --cut;
        }
        title = title.substr(0, cut) + "...";
    }
    return title;
}

ChatContext requestMessages(const std::vector<ChatMessage> &messages, int maxTokens) {
    // Three bytes a token is on the safe side for English and Czech.
    const auto tokens = [](const ChatMessage &m) { return m.content.size() / 3 + 4; };
    std::size_t total = 0;
    for (const auto &m : messages) {
        total += tokens(m);
    }
    std::size_t first = 0;
    while (maxTokens > 0 && total > static_cast<std::size_t>(maxTokens)) {
        std::size_t next = first + 1; // the next question starts the next exchange
        while (next < messages.size() && messages[next].role != "user") {
            ++next;
        }
        if (next >= messages.size()) {
            break;
        }
        for (; first < next; ++first) {
            total -= tokens(messages[first]);
        }
    }
    ChatContext context;
    context.omitted = first;
    context.messages = nlohmann::json::array();
    for (std::size_t i = first; i < messages.size(); ++i) {
        if (!messages[i].content.empty()) {
            context.messages.push_back({{"role", messages[i].role}, {"content", messages[i].content}});
        }
    }
    return context;
}

std::string defaultChatDirectory() {
    const char *xdg = std::getenv("XDG_DATA_HOME");
    const std::string base = (xdg != nullptr && xdg[0] == '/') ? xdg : expandHome("~/.local/share");
    return base + "/mcprack-tui/chats";
}

ChatStore::ChatStore(const std::string &instanceUrl, const std::string &base)
    : base_(base), directory_(base + "/" + urlEncode(instanceUrl)) {
}

std::string ChatStore::path(const std::string &id) const {
    // Ids are file names we made; never let one leave the directory.
    const bool valid = !id.empty() && id.find_first_not_of("0123456789abcdef-") == std::string::npos;
    return valid ? directory_ + "/" + id + ".json" : std::string();
}

std::string ChatStore::save(Conversation &conversation) const {
    std::error_code ec;
    fs::create_directories(fs::path(base_).parent_path().parent_path(), ec);
    // mcprack-tui, chats and the instance are ours and private.
    for (const std::string &dir : {fs::path(base_).parent_path().string(), base_, directory_}) {
        if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
            return std::strerror(errno);
        }
        if (::chmod(dir.c_str(), 0700) != 0) {
            return std::strerror(errno);
        }
    }
    conversation.updated = static_cast<std::int64_t>(std::time(nullptr));
    if (conversation.created == 0) {
        conversation.created = conversation.updated;
    }
    if (conversation.id.empty()) {
        std::random_device random;
        static const char *hex = "0123456789abcdef";
        std::string id = std::to_string(conversation.created) + "-";
        for (int i = 0; i < 8; ++i) {
            id += hex[random() % 16];
        }
        conversation.id = id;
    }
    const std::string file = path(conversation.id);
    if (file.empty()) {
        return _("Invalid conversation name.");
    }
    return writePrivateFile(file, toJson(conversation).dump(1, ' ', false, nlohmann::json::error_handler_t::replace));
}

bool ChatStore::load(const std::string &id, Conversation &conversation) const {
    const std::string file = path(id);
    std::error_code ec;
    if (file.empty() || !fs::is_regular_file(file, ec) || fs::file_size(file, ec) > 32u * 1024u * 1024u) {
        return false;
    }
    std::ifstream in(file);
    if (!in || !fromJson(nlohmann::json::parse(in, nullptr, false), conversation)) {
        return false;
    }
    conversation.id = id;
    return true;
}

std::vector<Conversation> ChatStore::list() const {
    std::vector<Conversation> found;
    std::error_code ec;
    for (fs::directory_iterator it(directory_, ec), end; !ec && it != end; it.increment(ec)) {
        Conversation c;
        if (it->path().extension() == ".json" && load(it->path().stem().string(), c)) {
            found.push_back(std::move(c));
        }
    }
    std::sort(found.begin(), found.end(), [](const Conversation &a, const Conversation &b) {
        return a.updated != b.updated ? a.updated > b.updated : a.id > b.id;
    });
    return found;
}

std::string ChatStore::remove(const std::string &id) const {
    std::error_code ec;
    fs::remove(path(id), ec);
    return ec ? ec.message() : std::string();
}

} // namespace mcpracktui

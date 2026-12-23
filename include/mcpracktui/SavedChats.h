#pragma once

#include "mcpracktui/Chat.h"

#include <functional>
#include <string>

namespace mcpracktui {

// Lists the saved conversations. Returns true with the one to open.
// `closeChat` is called before a conversation is deleted.
bool pickSavedChat(const ChatStore &store, const std::function<void(const std::string &id)> &closeChat,
                   Conversation &chosen);

} // namespace mcpracktui

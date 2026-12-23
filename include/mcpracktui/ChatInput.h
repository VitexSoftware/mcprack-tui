#pragma once

#include "mcpracktui/TV.h"

#include <string>

namespace mcpracktui {

// The message being written. Enter sends it (cmChatSend to the window),
// Ctrl-Enter and Alt-Enter start a new line, pasted line breaks stay.
class ChatInput : public TMemo {
public:
    explicit ChatInput(const TRect &bounds);

    std::string text();
    void clear();

    void handleEvent(TEvent &event) override;
    TColorAttr mapColor(uchar index) override;
};

} // namespace mcpracktui

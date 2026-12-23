#include "mcpracktui/ChatInput.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/WindowColors.h"

namespace mcpracktui {

ChatInput::ChatInput(const TRect &bounds) : TMemo(bounds, nullptr, nullptr, nullptr, 65000) {
}

std::string ChatInput::text() {
    std::string raw(bufLen, '\0');
    if (bufLen > 0) {
        raw.resize(getText(0, TSpan<char>(&raw[0], raw.size())));
    }
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '\r') {
            out += raw[i];
        } else if (i + 1 >= raw.size() || raw[i + 1] != '\n') {
            out += '\n';
        }
    }
    return out;
}

void ChatInput::clear() {
    setSelect(0, bufLen, False);
    deleteSelect();
    trackCursor(False);
    drawView();
}

void ChatInput::handleEvent(TEvent &event) {
    if (event.what == evKeyDown && (event.keyDown.controlKeyState & kbPaste) == 0) {
        const ushort key = event.keyDown.keyCode;
        const bool newLine = key == kbCtrlEnter || key == kbAltEnter ||
                             (key == kbEnter && (event.keyDown.controlKeyState & (kbCtrlShift | kbAltShift)) != 0);
        if (newLine) {
            insertText("\n", 1, False);
            trackCursor(False);
            clearEvent(event);
            return;
        }
        if (key == kbEnter) {
            message(owner, evCommand, cmChatSend, this);
            clearEvent(event);
            return;
        }
    }
    TMemo::handleEvent(event);
}

TColorAttr ChatInput::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(index == 2 ? 20 : 19, color) ? color : TMemo::mapColor(index);
}

} // namespace mcpracktui

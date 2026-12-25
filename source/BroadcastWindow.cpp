#include "mcpracktui/BroadcastWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/i18n.h"

#include <algorithm>

namespace mcpracktui {

BroadcastWindow::BroadcastWindow(const TRect &bounds)
    : TWindowInit(&TWindow::initFrame), TWindow(bounds, _("Shared prompt"), wnNoNumber) {
    options |= ofTileable;
    input_ = new ChatInput(TRect(0, 0, 10, 3));
    insert(input_);
    targets_ = new CheckList(TRect(0, 0, 10, 3), _("All windows"));
    insert(targets_);
    sequential_ = new tvw::CheckBox(TRect(0, 0, 10, 1), _("Chats one after another"));
    sequential_->setChecked(true);
    insert(sequential_);
    const std::pair<const char *, ushort> buttons[] = {
        {_("Send"), cmBroadcastSend}, {_("Reset"), cmBroadcastReset}, {_("Results"), cmBroadcastResults}};
    for (const auto &b : buttons) {
        TView *button = new AppButton(TRect(0, 0, 11, 2), b.first, b.second, bfNormal);
        insert(button);
        buttons_.push_back(button);
    }
    layout();
    input_->select();
}

// Short windows (tiled, minimized) lose the buttons first, then the list.
void BroadcastWindow::layout() {
    const int w = size.x;
    const int h = size.y;
    const bool buttons = h >= 12;
    const bool body = h >= 6;
    const int bottom = buttons ? h - 3 : h - 1;
    const int sequentialRow = bottom - 1;
    statusRow_ = body ? bottom - 2 : -1;
    const int inputBottom = body ? 1 + (h >= 14 ? 4 : 1) : h - 1;
    const auto place = [](TView *view, bool visible, TRect r) {
        if (visible) {
            view->changeBounds(r);
        }
        // Showing or hiding a view moves the focus, even when nothing changes.
        if (visible != ((view->state & sfVisible) != 0)) {
            view->setState(sfVisible, visible ? True : False);
        }
    };
    place(input_, h > 2, TRect(1, 1, w - 1, inputBottom));
    place(targets_, body && statusRow_ > inputBottom, TRect(1, inputBottom, w - 1, statusRow_));
    place(sequential_, body, TRect(1, sequentialRow, w - 1, sequentialRow + 1));
    const int width = std::max(4, std::min(13, (w - 2) / static_cast<int>(buttons_.size())));
    int x = 1;
    for (TView *button : buttons_) {
        place(button, buttons, TRect(x, bottom, x + width, h - 1));
        x += width;
    }
}

std::string BroadcastWindow::prompt() { return trim(input_->text()); }

void BroadcastWindow::clearPrompt() { input_->clear(); }

void BroadcastWindow::focusPrompt() { input_->select(); }

void BroadcastWindow::setStatus(const std::string &status) {
    status_ = status;
    drawView();
}

void BroadcastWindow::draw() {
    TWindow::draw();
    if (statusRow_ < 0) {
        return;
    }
    TDrawBuffer b;
    b.moveStr(0, fit(sanitize(status_), std::max(1, size.x - 4)), mapColor(6));
    writeLine(2, static_cast<short>(statusRow_), static_cast<short>(size.x - 4), 1, b);
}

void BroadcastWindow::changeBounds(const TRect &bounds) {
    TWindow::changeBounds(bounds);
    layout();
    redraw();
    drawView();
}

void BroadcastWindow::handleEvent(TEvent &event) {
    TWindow::handleEvent(event);
    // Enter in the input.
    if (event.what == evCommand && event.message.command == cmChatSend) {
        event.message.command = cmBroadcastSend;
        putEvent(event);
        clearEvent(event);
    }
}

void BroadcastWindow::shutDown() {
    input_ = nullptr;
    targets_ = nullptr;
    sequential_ = nullptr;
    buttons_.clear();
    TWindow::shutDown();
}

TColorAttr BroadcastWindow::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(index, color) ? color : TWindow::mapColor(index);
}

} // namespace mcpracktui

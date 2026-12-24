#include "mcpracktui/CheckList.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"

#include <algorithm>

namespace mcpracktui {

CheckList::CheckList(const TRect &bounds, const std::string &master, TScrollBar *bar)
    : TView(bounds), bar_(bar), master_(master) {
    options |= ofSelectable | ofFirstClick;
    eventMask |= evMouseWheel | evBroadcast;
}

void CheckList::showList(bool visible) {
    if (visible) {
        show();
        syncBar();
    } else {
        hide();
        if (bar_ != nullptr) {
            bar_->hide();
        }
    }
}

// The bar is there only when there is something to scroll to.
void CheckList::syncBar() {
    if (bar_ == nullptr || (state & sfVisible) == 0) {
        return;
    }
    const int page = std::max(1, size.y - (master_.empty() ? 0 : 1));
    const int last = std::max(0, static_cast<int>(items_.size()) - page);
    bar_->setParams(top_, 0, last, page, 1);
    if (last > 0) {
        bar_->show();
    } else {
        bar_->hide();
    }
}

void CheckList::setItems(std::vector<std::pair<int, std::string>> items) {
    if (items == items_) {
        return;
    }
    items_ = std::move(items);
    moveTo(focused_);
}

std::vector<int> CheckList::checkedIds() const {
    std::vector<int> ids;
    for (const auto &item : items_) {
        if (unchecked_.count(item.first) == 0) {
            ids.push_back(item.first);
        }
    }
    return ids;
}

int CheckList::rows() const { return static_cast<int>(items_.size()) + (master_.empty() ? 0 : 1); }

bool CheckList::allChecked() const { return !items_.empty() && checkedIds().size() == items_.size(); }

// The master box stays in the first line; only the items scroll.
void CheckList::draw() {
    const int fixed = master_.empty() ? 0 : 1;
    const TColorAttr normal(TColor(TColorRGB(0xE0E0E0)), TColor(TColorRGB(kWindowBg)));
    const TColorAttr focused(TColor(TColorRGB(0xFFFFFF)), TColor(TColorRGB(kFieldBg)));
    for (int y = 0; y < size.y; ++y) {
        const int row = y < fixed ? 0 : top_ + y;
        std::string text;
        if (y < fixed) {
            text = std::string(allChecked() ? "[X] " : "[ ] ") + master_;
        } else if (row - fixed < static_cast<int>(items_.size())) {
            const auto &item = items_[static_cast<std::size_t>(row - fixed)];
            text = std::string(unchecked_.count(item.first) == 0 ? "[X] " : "[ ] ") + item.second;
        }
        const TColorAttr color = !text.empty() && row == focused_ && (state & sfFocused) != 0 ? focused : normal;
        TDrawBuffer b;
        b.moveChar(0, ' ', color, size.x);
        b.moveStr(1, fit(text, std::max(1, size.x - 2)), color);
        writeLine(0, static_cast<short>(y), size.x, 1, b);
    }
}

void CheckList::toggle(int row) {
    const int fixed = master_.empty() ? 0 : 1;
    if (row < fixed) {
        if (allChecked()) {
            for (const auto &item : items_) {
                unchecked_.insert(item.first);
            }
        } else {
            unchecked_.clear();
        }
    } else if (row - fixed < static_cast<int>(items_.size())) {
        const int id = items_[static_cast<std::size_t>(row - fixed)].first;
        if (unchecked_.erase(id) == 0) {
            unchecked_.insert(id);
        }
    }
    drawView();
    if (onChange) {
        onChange();
    }
}

void CheckList::moveTo(int row) {
    const int fixed = master_.empty() ? 0 : 1;
    focused_ = std::max(0, std::min(row, rows() - 1));
    const int visible = std::max(1, size.y - fixed);
    const int item = focused_ - fixed;
    if (item >= 0) {
        top_ = std::max(std::min(top_, item), item - visible + 1);
    }
    top_ = std::max(0, std::min(top_, static_cast<int>(items_.size()) - visible));
    syncBar();
    drawView();
}

void CheckList::handleEvent(TEvent &event) {
    TView::handleEvent(event);
    const int fixed = master_.empty() ? 0 : 1;
    if (event.what == evBroadcast) {
        if (bar_ != nullptr && event.message.command == cmScrollBarChanged && event.message.infoPtr == bar_) {
            top_ = bar_->value;
            drawView();
        }
        return;
    }
    if (event.what == evMouseDown) {
        const TPoint at = makeLocal(event.mouse.where);
        const int row = at.y < fixed ? 0 : top_ + at.y;
        if (row >= 0 && row < rows()) {
            moveTo(row);
            toggle(row);
        }
    } else if (event.what == evMouseWheel && (state & sfVisible) != 0 && mouseInView(event.mouse.where)) {
        // Turbo Vision offers the wheel to every view, hidden ones included.
        // As on a web page, the wheel scrolls and leaves the focus alone.
        const int page = std::max(1, size.y - fixed);
        const int last = std::max(0, static_cast<int>(items_.size()) - page);
        top_ = std::max(0, std::min(top_ + (event.mouse.wheel == mwUp ? -3 : 3), last));
        syncBar();
        drawView();
    } else if (event.what == evKeyDown && event.keyDown.keyCode == kbUp) {
        moveTo(focused_ - 1);
    } else if (event.what == evKeyDown && event.keyDown.keyCode == kbDown) {
        moveTo(focused_ + 1);
    } else if (event.what == evKeyDown && event.keyDown.charScan.charCode == ' ') {
        toggle(focused_);
    } else {
        return;
    }
    clearEvent(event);
}

void CheckList::setState(ushort aState, Boolean enable) {
    TView::setState(aState, enable);
    if ((aState & (sfFocused | sfSelected | sfActive)) != 0) {
        drawView();
    }
}

void CheckList::changeBounds(const TRect &bounds) {
    setBounds(bounds);
    moveTo(focused_);
}

} // namespace mcpracktui

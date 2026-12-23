#include "mcpracktui/TranscriptView.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"

#include <algorithm>

namespace mcpracktui {

std::vector<std::string> wrapKeepingIndent(const std::string &text, int width) {
    width = std::max(width, 2);
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        std::string expanded;
        for (std::size_t i = start; i < end; ++i) {
            if (text[i] == '\t') {
                expanded += "    ";
            } else if (text[i] != '\r') {
                expanded += text[i];
            }
        }
        start = end + 1;
        const std::string line = sanitize(expanded);
        const std::size_t indent = std::min(line.find_first_not_of(' '), line.size());
        const std::string margin = indent < static_cast<std::size_t>(width) / 2 ? line.substr(0, indent) : "";

        std::size_t from = 0;
        bool first = true;
        while (true) {
            const int room = width - (first ? 0 : static_cast<int>(margin.size()));
            std::size_t at = from, space = 0, used = 0;
            std::size_t cut = line.size();
            while (at < line.size()) {
                std::size_t next = at, w = used;
                if (!TText::next(line, next, w)) {
                    break;
                }
                if (w > static_cast<std::size_t>(room)) {
                    // Break at the last space behind the indentation, else inside the word.
                    cut = line[at] == ' ' ? at : space > std::max(from, indent) ? space : at > from ? at : next;
                    break;
                }
                if (line[at] == ' ') {
                    space = at;
                }
                at = next;
                used = w;
            }
            lines.push_back((first ? "" : margin) + line.substr(from, cut - from));
            from = cut;
            while (from < line.size() && line[from] == ' ') {
                ++from;
            }
            if (from >= line.size()) {
                break;
            }
            first = false;
        }
    }
    return lines;
}

TranscriptView::TranscriptView(const TRect &bounds, TScrollBar *vScrollBar) : TScroller(bounds, nullptr, vScrollBar) {
    options |= ofSelectable;
}

bool TranscriptView::atEnd() const {
    return delta.y + size.y >= limit.y;
}

void TranscriptView::setBlocks(std::vector<TranscriptBlock> blocks) {
    // While an answer streams in, only the last blocks change.
    std::size_t same = 0;
    while (same < blocks.size() && same < blocks_.size() && blocks[same].kind == blocks_[same].kind &&
           blocks[same].text == blocks_[same].text) {
        ++same;
    }
    const bool follow = atEnd();
    blocks_ = std::move(blocks);
    wrapFrom(same);
    show(follow);
}

void TranscriptView::wrapFrom(std::size_t first) {
    if (first < starts_.size()) {
        lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(starts_[first]), lines_.end());
        starts_.resize(first);
    }
    for (std::size_t i = first; i < blocks_.size(); ++i) {
        starts_.push_back(lines_.size());
        const auto kind = blocks_[i].kind;
        if ((kind == TranscriptBlock::UserName || kind == TranscriptBlock::AssistantName) && !lines_.empty()) {
            lines_.push_back({kind, {}});
        }
        for (auto &line : wrapKeepingIndent(blocks_[i].text, size.x)) {
            lines_.push_back({kind, std::move(line)});
        }
    }
}

void TranscriptView::show(bool follow) {
    const int count = static_cast<int>(lines_.size());
    setLimit(size.x, count);
    if (follow) {
        scrollTo(0, std::max(0, count - size.y));
    }
    drawView();
}

void TranscriptView::changeBounds(const TRect &bounds) {
    const bool follow = atEnd();
    TScroller::changeBounds(bounds);
    wrapFrom(0);
    show(follow);
}

void TranscriptView::draw() {
    const TColor background = TColorRGB(kWindowBg);
    for (int y = 0; y < size.y; ++y) {
        const std::size_t at = static_cast<std::size_t>(delta.y + y);
        uint32_t fg = 0xF0F0F0;
        if (at < lines_.size()) {
            switch (lines_[at].kind) {
            case TranscriptBlock::User: fg = 0xF5DEB3; break;
            case TranscriptBlock::UserName: fg = 0xF2C23E; break;
            case TranscriptBlock::AssistantName: fg = 0x6FC3FF; break;
            case TranscriptBlock::Note: fg = 0x8FA0B8; break;
            case TranscriptBlock::Error: fg = 0xFF8080; break;
            case TranscriptBlock::Assistant: break;
            }
        }
        const TColorAttr color(TColor(TColorRGB(fg)), background);
        TDrawBuffer b;
        b.moveChar(0, ' ', color, static_cast<ushort>(size.x));
        if (at < lines_.size()) {
            b.moveStr(0, lines_[at].text, color, static_cast<ushort>(size.x));
        }
        writeLine(0, y, size.x, 1, b);
    }
}

void TranscriptView::handleEvent(TEvent &event) {
    TScroller::handleEvent(event);
    int to = delta.y;
    if (event.what == evKeyDown) {
        switch (event.keyDown.keyCode) {
        case kbUp: --to; break;
        case kbDown: ++to; break;
        case kbPgUp: to -= size.y - 1; break;
        case kbPgDn: to += size.y - 1; break;
        case kbHome: to = 0; break;
        case kbEnd: to = limit.y; break;
        default: return;
        }
    } else if (event.what == evMouseWheel) {
        to += event.mouse.wheel == mwUp ? -3 : event.mouse.wheel == mwDown ? 3 : 0;
    } else {
        return;
    }
    scrollTo(0, std::max(0, std::min(to, limit.y - size.y)));
    clearEvent(event);
}

TColorAttr TranscriptView::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(6, color) ? color : TScroller::mapColor(index);
}

} // namespace mcpracktui

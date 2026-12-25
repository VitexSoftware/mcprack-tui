#include "mcpracktui/ApprovalPanel.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <vector>

namespace mcpracktui {

void ApprovalPanel::set(const std::string &name, const std::string &arguments, bool destructive, bool elsewhere) {
    elsewhere_ = elsewhere;
    name_ = name;
    arguments_ = arguments;
    destructive_ = destructive;
    drawView();
}

bool ApprovalPanel::framed() const {
    return size.y >= 3 && size.x >= 8;
}

std::vector<std::string> ApprovalPanel::lines() const {
    const int width = std::max(1, size.x - (framed() ? 4 : 0));
    std::vector<std::string> out =
        wrap(destructive_ ? std::string("[") + _("destructive") + "] " + name_ : name_, width);
    for (auto &line : wrap(arguments_, width)) {
        out.push_back(std::move(line));
    }
    return out;
}

bool ApprovalPanel::showsAll() const {
    return static_cast<int>(lines().size()) <= (framed() ? size.y - 2 : size.y);
}

// Framed from three rows up; a lower window gets the text alone.
void ApprovalPanel::draw() {
    const TColorAttr color(TColor(TColorRGB(destructive_ ? 0xFFFFFF : 0x000000)),
                           TColor(TColorRGB(destructive_ ? 0xA01818 : 0xF2C23E)));
    const bool frame = framed();
    const int indent = frame ? 2 : 0;
    const int width = std::max(1, size.x - 2 * indent);
    const int rows = frame ? size.y - 2 : size.y;

    std::vector<std::string> text = lines();
    // Say that something is missing, and what to do when it is nowhere else.
    if (static_cast<int>(text.size()) > rows && rows > 0) {
        text.resize(static_cast<std::size_t>(rows));
        text.back() = elsewhere_ ? trim(fit(text.back(), std::max(0, width - 4))) + " ..."
                                 : fit(_("... enlarge the window to allow it"), width);
    }

    for (int y = 0; y < size.y; ++y) {
        TDrawBuffer b;
        b.moveChar(0, ' ', color, static_cast<ushort>(size.x));
        if (frame && (y == 0 || y == size.y - 1)) {
            b.moveStr(0, y == 0 ? "╔" : "╚", color);
            for (int x = 1; x < size.x - 1; ++x) {
                b.moveStr(static_cast<ushort>(x), "═", color);
            }
            b.moveStr(static_cast<ushort>(size.x - 1), y == 0 ? "╗" : "╝", color);
            if (y == 0) {
                const std::string title = " " + std::string(_("The model wants to run a tool")) + " ";
                b.moveStr(2, fit(title, std::min(strwidth(title), size.x - 4)), color);
            }
        } else {
            const int at = frame ? y - 1 : y;
            if (frame) {
                b.moveStr(0, "║", color);
                b.moveStr(static_cast<ushort>(size.x - 1), "║", color);
            }
            if (at < static_cast<int>(text.size())) {
                b.moveStr(static_cast<ushort>(indent), text[static_cast<std::size_t>(at)], color);
            }
        }
        writeLine(0, static_cast<short>(y), static_cast<short>(size.x), 1, b);
    }
}

} // namespace mcpracktui

#include "mcpracktui/AppStatusLine.h"
#include "mcpracktui/Dialogs.h"

#include <algorithm>

namespace mcpracktui {

void AppStatusLine::setInstance(const std::string &instance) {
    if (instance != instance_) {
        instance_ = instance;
        drawView();
    }
}

void AppStatusLine::setActivity(const std::string &activity) {
    if (activity != activity_) {
        activity_ = activity;
        drawView();
    }
}

void AppStatusLine::draw() {
    TDrawBuffer b;
    const TAttrPair normal = getColor(0x0301);
    const TColorAttr accent(TColor(TColorRGB(0xF2C23E)), TColor(TColorRGB(kWindowBg)));
    b.moveChar(0, ' ', normal, static_cast<ushort>(size.x));

    const std::string badge = instance_.empty() ? std::string() : " " + instance_ + " ";
    const int width = std::min(strwidth(badge), size.x);
    const int right = size.x - width;
    int used = 0;
    // TStatusLine::drawSelect() is private, so the shortcuts are drawn here.
    for (TStatusItem *item = items; item != nullptr; item = item->next) {
        if (item->text == nullptr) {
            continue;
        }
        const int length = cstrlen(item->text);
        if (used + length + 2 <= right) {
            b.moveCStr(static_cast<ushort>(used + 1), item->text, normal);
        }
        used += length + 2;
    }
    if (used + 4 < right && !activity_.empty()) {
        b.moveStr(static_cast<ushort>(used + 1), fit(activity_, right - used - 2), normal);
    }
    b.moveStr(static_cast<ushort>(right), fit(badge, width), accent);
    writeLine(0, 0, static_cast<ushort>(size.x), 1, b);
}

} // namespace mcpracktui

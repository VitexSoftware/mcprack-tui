#include "mcpracktui/AppDeskTop.h"

#include <cstdint>

namespace mcpracktui {

namespace {

// The pixels of mcprack/static/pida.svg of the server, cropped. '.' is
// transparent, the letters are the colours of colorOf().
constexpr const char *kLooper[] = {
    "......ggg........",
    ".....gglggg......",
    ".....gggggg......",
    ".....gggggg......",
    ".....glgglg......",
    ".....dddddd......",
    "....ggg..ggg.....",
    "....ggg..ggg.oood",
    "ggggggg..ggggooed",
    "glggglg..glggoood",
    "ddddddd..dddddddd",
    "dd..dd....d.d....",
};

constexpr int kRows = sizeof(kLooper) / sizeof(kLooper[0]);
constexpr int kColumns = 17;
// A terminal cell is about twice as tall as wide, so a pixel takes two cells.
constexpr int kPixelWidth = 2;

uint32_t colorOf(char pixel) {
    switch (pixel) {
    case 'd': return 0x244B35;
    case 'g': return 0x65AD4B;
    case 'l': return 0xA5D66A;
    case 'o': return 0x8EA24A;
    default: return 0x1F1A26; // 'e', the eye
    }
}

} // namespace

void AppBackground::draw() {
    const int left = (size.x - kColumns * kPixelWidth) / 2;
    const int top = (size.y - kRows) / 2;
    const bool fits = size.x >= kColumns * kPixelWidth && size.y >= kRows;
    TDrawBuffer b;
    for (int y = 0; y < size.y; ++y) {
        b.moveChar(0, pattern, getColor(0x01), size.x);
        const int row = y - top;
        if (fits && row >= 0 && row < kRows) {
            for (int column = 0; column < kColumns; ++column) {
                const char pixel = kLooper[row][column];
                if (pixel != '.') {
                    const TColor color = TColorRGB(colorOf(pixel));
                    b.moveChar(static_cast<ushort>(left + column * kPixelWidth), ' ',
                               TColorAttr(color, color), kPixelWidth);
                }
            }
        }
        writeLine(0, y, size.x, 1, b);
    }
}

AppDeskTop::AppDeskTop(const TRect &bounds)
    : TDeskInit(&AppDeskTop::createAppBackground), TDeskTop(bounds) {
    // TDeskTop's constructor names TDeskInit itself, but as a virtual base it
    // is initialised only here, by the most derived class.
}

TBackground *AppDeskTop::createAppBackground(TRect bounds) { return new AppBackground(bounds, '\xB1'); }

} // namespace mcpracktui

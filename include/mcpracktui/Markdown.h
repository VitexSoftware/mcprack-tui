#pragma once

#include <functional>
#include <string>
#include <vector>

// Markdown of an answer laid out into styled lines. No Turbo Vision dependency.
namespace mcpracktui {

enum TextStyle : unsigned {
    kBold = 1u << 0,
    kItalic = 1u << 1,
    kStrike = 1u << 2,
    kCode = 1u << 3,
    kHeading = 1u << 4,
    kLink = 1u << 5,
    kQuote = 1u << 6,
    kMuted = 1u << 7,
    kCodeBlock = 1u << 8, // such a line is padded to the full width
};

struct StyledSpan {
    std::string text;
    unsigned style = 0;
};

using StyledLine = std::vector<StyledSpan>;

// Columns a piece of UTF-8 text takes on the screen.
using CellWidth = std::function<int(const std::string &)>;

// Lines of at most `width` cells (at least 2). Control characters are removed.
std::vector<StyledLine> renderMarkdown(const std::string &text, int width, const CellWidth &cells);

} // namespace mcpracktui

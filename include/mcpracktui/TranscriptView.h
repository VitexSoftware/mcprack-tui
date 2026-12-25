#pragma once

#include "mcpracktui/Markdown.h"
#include "mcpracktui/TV.h"

#include <cstddef>
#include <string>
#include <vector>

namespace mcpracktui {

struct TranscriptBlock {
    enum Kind { User, Assistant, UserName, AssistantName, Note, Error };
    Kind kind;
    std::string text;
};

// The conversation, wrapped to the width. Answers are formatted from Markdown
// unless the source is asked for; other text keeps its indentation. It follows
// the end unless the user scrolled up.
class TranscriptView : public TScroller {
public:
    TranscriptView(const TRect &bounds, TScrollBar *vScrollBar);

    void setBlocks(std::vector<TranscriptBlock> blocks);
    void setFormatted(bool formatted);
    bool formatted() const { return formatted_; }

    void draw() override;
    void changeBounds(const TRect &bounds) override;
    void handleEvent(TEvent &event) override;
    TColorAttr mapColor(uchar index) override;

private:
    struct Line {
        TranscriptBlock::Kind kind;
        StyledLine text;
    };
    bool atEnd() const;
    void wrapFrom(std::size_t first);
    void show(bool follow);

    std::vector<TranscriptBlock> blocks_;
    std::vector<std::size_t> starts_; // first line of every block
    std::vector<Line> lines_;
    bool formatted_ = true;
};

// Lines of at most `width` cells; leading spaces stay.
std::vector<std::string> wrapKeepingIndent(const std::string &text, int width);

} // namespace mcpracktui

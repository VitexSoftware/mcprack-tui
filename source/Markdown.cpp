#include "mcpracktui/Markdown.h"
#include "mcpracktui/Util.h"

#include <md4c.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace mcpracktui {

namespace {

// Deeper quotes and lists stay at this level: the tree is walked recursively.
constexpr std::size_t kMaxDepth = 32;
// Narrower than this, quotes and lists are not indented any further.
constexpr int kMinText = 4;
// What a table column needs at least, unless its content is shorter.
constexpr int kMinColumn = 6;

struct Node {
    enum Kind { Document, Quote, List, Item, Paragraph, Heading, Code, Rule, Table, Row, Cell };
    Kind kind = Document;
    std::vector<Node> children;
    StyledLine text;         // inline content; '\n' breaks the line
    std::string info;        // language of a code block
    bool implicit = false;   // text of a tight list item
    bool tight = false;      // list
    bool ordered = false;    // list
    unsigned number = 1;     // of the first item
    char delimiter = '.';
    char task = 0;           // item: ' ' or 'x'
    bool header = false;     // cell
    MD_ALIGN align = MD_ALIGN_DEFAULT;
};

void append(StyledLine &line, const std::string &text, unsigned style) {
    if (text.empty()) {
        return;
    }
    if (!line.empty() && line.back().style == style) {
        line.back().text += text;
    } else {
        line.push_back({text, style});
    }
}

// Tabs as spaces, other control characters removed; newlines stay.
std::string clean(const std::string &text) {
    std::string out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        std::string line;
        for (std::size_t i = start; i < end; ++i) {
            if (text[i] == '\t') {
                line += "    ";
            } else if (text[i] != '\r') {
                line += text[i];
            }
        }
        out += sanitize(line);
        if (end == text.size()) {
            break;
        }
        out += '\n';
        start = end + 1;
    }
    return out;
}

std::string utf8(unsigned long c) {
    if (c == 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
        c = 0xFFFD;
    }
    std::string out;
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    return out;
}

// Numeric and the common named entities; the others stay as written.
std::string decodeEntity(const std::string &entity) {
    if (entity.size() > 3 && entity[1] == '#') {
        const bool hex = entity[2] == 'x' || entity[2] == 'X';
        return utf8(std::strtoul(entity.c_str() + (hex ? 3 : 2), nullptr, hex ? 16 : 10));
    }
    static const std::pair<const char *, unsigned long> named[] = {
        {"&amp;", '&'},      {"&lt;", '<'},       {"&gt;", '>'},       {"&quot;", '"'},
        {"&apos;", '\''},    {"&nbsp;", ' '},     {"&ndash;", 0x2013}, {"&mdash;", 0x2014},
        {"&hellip;", 0x2026}, {"&bull;", 0x2022}, {"&middot;", 0xB7},  {"&deg;", 0xB0},
        {"&times;", 0xD7},   {"&copy;", 0xA9},    {"&reg;", 0xAE},     {"&trade;", 0x2122},
        {"&euro;", 0x20AC},  {"&larr;", 0x2190},  {"&rarr;", 0x2192}};
    for (const auto &n : named) {
        if (entity == n.first) {
            return utf8(n.second);
        }
    }
    return entity;
}

struct Builder {
    Node root;
    std::vector<Node *> stack{&root};
    std::vector<unsigned> styles{0};
    struct Link {
        std::string url;
        std::string text;
    };
    std::vector<Link> links;

    // Only the node on top of the stack grows, so the pointers below stay valid.
    Node &open(Node::Kind kind) {
        Node &parent = *stack.back();
        parent.children.emplace_back();
        parent.children.back().kind = kind;
        stack.push_back(&parent.children.back());
        return *stack.back();
    }

    Node &openContainer(Node::Kind kind) {
        if (stack.size() >= kMaxDepth) {
            stack.push_back(stack.back());
            return ignored = Node();
        }
        return open(kind);
    }
    Node ignored;

    // Where inline content goes.
    Node &textNode() {
        Node &top = *stack.back();
        if (top.kind == Node::Paragraph || top.kind == Node::Heading || top.kind == Node::Code ||
            top.kind == Node::Cell) {
            return top;
        }
        if (top.children.empty() || !top.children.back().implicit) {
            top.children.emplace_back();
            top.children.back().kind = Node::Paragraph;
            top.children.back().implicit = true;
        }
        return top.children.back();
    }

    void add(const std::string &text, unsigned style) {
        append(textNode().text, text, style);
        if (!links.empty()) {
            links.back().text += text;
        }
    }
};

std::string attribute(const MD_ATTRIBUTE &a) {
    return a.text == nullptr ? std::string() : std::string(a.text, a.size);
}

int enterBlock(MD_BLOCKTYPE type, void *detail, void *userdata) {
    Builder &b = *static_cast<Builder *>(userdata);
    switch (type) {
    case MD_BLOCK_QUOTE:
        b.openContainer(Node::Quote);
        break;
    case MD_BLOCK_UL: {
        Node &n = b.openContainer(Node::List);
        n.tight = static_cast<MD_BLOCK_UL_DETAIL *>(detail)->is_tight != 0;
        break;
    }
    case MD_BLOCK_OL: {
        const auto *d = static_cast<MD_BLOCK_OL_DETAIL *>(detail);
        Node &n = b.openContainer(Node::List);
        n.ordered = true;
        n.tight = d->is_tight != 0;
        n.number = d->start;
        n.delimiter = d->mark_delimiter;
        break;
    }
    case MD_BLOCK_LI: {
        const auto *d = static_cast<MD_BLOCK_LI_DETAIL *>(detail);
        Node &n = b.openContainer(Node::Item);
        n.task = d->is_task ? (d->task_mark == ' ' ? ' ' : 'x') : 0;
        break;
    }
    case MD_BLOCK_P:
        b.open(Node::Paragraph);
        break;
    case MD_BLOCK_H:
        b.open(Node::Heading);
        break;
    case MD_BLOCK_CODE:
        b.open(Node::Code).info = clean(attribute(static_cast<MD_BLOCK_CODE_DETAIL *>(detail)->lang));
        break;
    case MD_BLOCK_HR:
        b.open(Node::Rule);
        break;
    case MD_BLOCK_TABLE:
        b.open(Node::Table);
        break;
    case MD_BLOCK_TR:
        b.open(Node::Row);
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
        Node &n = b.open(Node::Cell);
        n.header = type == MD_BLOCK_TH;
        n.align = static_cast<MD_BLOCK_TD_DETAIL *>(detail)->align;
        break;
    }
    default: // document, table head and body, raw HTML
        break;
    }
    return 0;
}

int leaveBlock(MD_BLOCKTYPE type, void *, void *userdata) {
    Builder &b = *static_cast<Builder *>(userdata);
    switch (type) {
    case MD_BLOCK_DOC:
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_HTML:
        break;
    default:
        b.stack.pop_back();
        break;
    }
    return 0;
}

int enterSpan(MD_SPANTYPE type, void *detail, void *userdata) {
    Builder &b = *static_cast<Builder *>(userdata);
    unsigned style = b.styles.back();
    switch (type) {
    case MD_SPAN_EM: style |= kItalic; break;
    case MD_SPAN_STRONG: style |= kBold; break;
    case MD_SPAN_DEL: style |= kStrike; break;
    case MD_SPAN_CODE: style |= kCode; break;
    case MD_SPAN_A:
        style |= kLink;
        b.links.push_back({attribute(static_cast<MD_SPAN_A_DETAIL *>(detail)->href), {}});
        break;
    case MD_SPAN_IMG:
        style |= kLink;
        b.links.push_back({attribute(static_cast<MD_SPAN_IMG_DETAIL *>(detail)->src), {}});
        break;
    default: break;
    }
    b.styles.push_back(style);
    return 0;
}

int leaveSpan(MD_SPANTYPE type, void *, void *userdata) {
    Builder &b = *static_cast<Builder *>(userdata);
    b.styles.pop_back();
    if ((type == MD_SPAN_A || type == MD_SPAN_IMG) && !b.links.empty()) {
        const Builder::Link link = std::move(b.links.back());
        b.links.pop_back();
        const std::string url = clean(link.url);
        if (!url.empty() && url != link.text && url != "mailto:" + link.text && url != "http://" + link.text) {
            const unsigned style = (b.styles.back() & ~kLink) | kMuted;
            b.add(link.text.empty() ? url : " (" + url + ")", style);
        }
    }
    return 0;
}

int textPiece(MD_TEXTTYPE type, const MD_CHAR *data, MD_SIZE size, void *userdata) {
    Builder &b = *static_cast<Builder *>(userdata);
    const unsigned style = b.styles.back();
    switch (type) {
    case MD_TEXT_BR:
    case MD_TEXT_SOFTBR:
        // Models mean their line breaks.
        b.add("\n", style);
        break;
    case MD_TEXT_NULLCHAR:
        b.add(utf8(0xFFFD), style);
        break;
    case MD_TEXT_ENTITY:
        // A decoded newline is not a line break.
        b.add(sanitize(decodeEntity(std::string(data, size))), style);
        break;
    default:
        b.add(clean(std::string(data, size)), style);
        break;
    }
    return 0;
}

using Lines = std::vector<StyledLine>;

class Layout {
public:
    explicit Layout(const CellWidth &cells) : cells_(cells) {}

    Lines blocks(const std::vector<Node> &nodes, int width, bool separated) const {
        Lines out;
        for (const Node &node : nodes) {
            Lines lines = block(node, width);
            if (lines.empty()) {
                continue;
            }
            if (separated && !out.empty()) {
                out.emplace_back();
            }
            std::move(lines.begin(), lines.end(), std::back_inserter(out));
        }
        return out;
    }

private:
    int width(const StyledLine &line) const {
        int w = 0;
        for (const auto &span : line) {
            w += cells_(span.text);
        }
        return w;
    }

    // Breaks at spaces; `hard` cuts anywhere and loses nothing, for code.
    Lines wrap(const StyledLine &content, int room, bool hard) const {
        std::string text;
        std::vector<unsigned> styles; // of every byte
        for (const auto &span : content) {
            text += span.text;
            styles.insert(styles.end(), span.text.size(), span.style);
        }
        Lines out;
        const auto emit = [&](std::size_t from, std::size_t to) {
            StyledLine line;
            for (std::size_t i = from; i < to;) {
                std::size_t j = i + 1;
                while (j < to && styles[j] == styles[i]) {
                    ++j;
                }
                append(line, text.substr(i, j - i), styles[i]);
                i = j;
            }
            out.push_back(std::move(line));
        };
        std::size_t start = 0;
        while (start <= text.size()) {
            const std::size_t end = std::min(text.find('\n', start), text.size());
            std::size_t from = start;
            do {
                std::size_t at = from, space = from;
                int used = 0;
                while (at < end) {
                    std::size_t next = at + 1;
                    while (next < end && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) {
                        ++next;
                    }
                    const int w = cells_(text.substr(at, next - at));
                    if (used + w > room && at > from) {
                        break;
                    }
                    if (text[at] == ' ') {
                        space = at;
                    }
                    used += w;
                    at = next;
                }
                std::size_t cut = at;
                if (at < end && !hard && text[at] != ' ' && space > from) {
                    cut = space;
                }
                emit(from, cut);
                from = cut;
                while (!hard && from < end && text[from] == ' ') {
                    ++from;
                }
            } while (from < end);
            start = end + 1;
        }
        return out;
    }

    static Lines prefixed(Lines lines, const StyledSpan &first, const StyledSpan &rest) {
        for (std::size_t i = 0; i < lines.size(); ++i) {
            lines[i].insert(lines[i].begin(), i == 0 ? first : rest);
        }
        return lines;
    }

    Lines block(const Node &node, int room) const {
        switch (node.kind) {
        case Node::Paragraph:
            return wrap(node.text, room, false);
        case Node::Heading: {
            StyledLine text = node.text;
            for (auto &span : text) {
                span.style |= kHeading | kBold;
            }
            return wrap(text, room, false);
        }
        case Node::Code:
            return code(node, room);
        case Node::Rule: {
            std::string rule;
            for (int i = 0; i < room; ++i) {
                rule += "─";
            }
            return {{{rule, kMuted}}};
        }
        case Node::Quote: {
            if (room - 2 < kMinText) {
                return blocks(node.children, room, true);
            }
            Lines lines = blocks(node.children, room - 2, true);
            for (auto &line : lines) {
                for (auto &span : line) {
                    span.style |= kQuote;
                }
            }
            return prefixed(std::move(lines), {"│ ", kMuted}, {"│ ", kMuted});
        }
        case Node::List:
            return list(node, room);
        case Node::Item: // only when nesting was cut off
            return blocks(node.children, room, false);
        case Node::Table:
            return table(node, room);
        default:
            return blocks(node.children, room, true);
        }
    }

    Lines list(const Node &node, int room) const {
        Lines out;
        unsigned number = node.number;
        for (const Node &item : node.children) {
            if (item.kind != Node::Item) {
                Lines lines = block(item, room);
                std::move(lines.begin(), lines.end(), std::back_inserter(out));
                continue;
            }
            std::string marker = node.ordered ? std::to_string(number++) + node.delimiter + " " : "• ";
            if (item.task != 0) {
                marker += std::string("[") + item.task + "] ";
            }
            const int indent = cells_(marker);
            const bool fits = room - indent >= kMinText;
            Lines lines = blocks(item.children, fits ? room - indent : room, !node.tight);
            if (lines.empty()) {
                lines.emplace_back();
            }
            if (fits) {
                lines = prefixed(std::move(lines), {marker, kMuted}, {std::string(indent, ' '), 0});
            }
            if (!node.tight && !out.empty()) {
                out.emplace_back();
            }
            std::move(lines.begin(), lines.end(), std::back_inserter(out));
        }
        return out;
    }

    Lines code(const Node &node, int room) const {
        std::string content;
        for (const auto &span : node.text) {
            content += span.text;
        }
        if (!content.empty() && content.back() == '\n') {
            content.pop_back();
        }
        Lines out;
        if (!node.info.empty()) {
            out = wrap({{node.info, kCodeBlock | kMuted}}, room, true);
        }
        for (auto &line : wrap({{content, kCodeBlock}}, room, true)) {
            out.push_back(std::move(line));
        }
        for (auto &line : out) {
            append(line, std::string(static_cast<std::size_t>(std::max(0, room - width(line))), ' '), kCodeBlock);
        }
        return out;
    }

    Lines table(const Node &node, int room) const {
        std::size_t columns = 0;
        for (const Node &row : node.children) {
            columns = std::max(columns, row.children.size());
        }
        if (columns == 0) {
            return {};
        }
        std::vector<int> natural(columns, 1);
        for (const Node &row : node.children) {
            for (std::size_t c = 0; c < row.children.size(); ++c) {
                for (const auto &line : wrap(row.children[c].text, 1 << 20, false)) {
                    natural[c] = std::max(natural[c], width(line));
                }
            }
        }
        std::vector<int> minimum(columns);
        const int available = room - 3 * static_cast<int>(columns - 1);
        int needed = 0;
        for (std::size_t c = 0; c < columns; ++c) {
            minimum[c] = std::min(natural[c], kMinColumn);
            needed += minimum[c];
        }
        if (needed > available) {
            return records(node, room);
        }
        const std::vector<int> widths = fitColumns(minimum, natural, available);

        Lines out;
        for (const Node &row : node.children) {
            const bool header = !row.children.empty() && row.children.front().header;
            std::vector<Lines> cells(columns);
            std::size_t height = 1;
            for (std::size_t c = 0; c < row.children.size(); ++c) {
                StyledLine text = row.children[c].text;
                for (auto &span : text) {
                    span.style |= header ? kBold : 0u;
                }
                cells[c] = wrap(text, widths[c], false);
                height = std::max(height, cells[c].size());
            }
            for (std::size_t y = 0; y < height; ++y) {
                StyledLine line;
                for (std::size_t c = 0; c < columns; ++c) {
                    if (c > 0) {
                        append(line, " │ ", kMuted);
                    }
                    const StyledLine part = y < cells[c].size() ? cells[c][y] : StyledLine();
                    const int space = std::max(0, widths[c] - width(part));
                    const MD_ALIGN align = c < row.children.size() ? row.children[c].align : MD_ALIGN_DEFAULT;
                    const int before = align == MD_ALIGN_RIGHT    ? space
                                       : align == MD_ALIGN_CENTER ? space / 2
                                                                  : 0;
                    append(line, std::string(static_cast<std::size_t>(before), ' '), 0);
                    for (const auto &span : part) {
                        append(line, span.text, span.style);
                    }
                    append(line, std::string(static_cast<std::size_t>(space - before), ' '), 0);
                }
                out.push_back(std::move(line));
            }
            if (header) {
                std::string rule;
                for (std::size_t c = 0; c < columns; ++c) {
                    rule += c > 0 ? "─┼─" : "";
                    for (int i = 0; i < widths[c]; ++i) {
                        rule += "─";
                    }
                }
                out.push_back({{rule, kMuted}});
            }
        }
        return out;
    }

    // A table too wide for the window: "header: value" below each other.
    Lines records(const Node &node, int room) const {
        Lines out;
        const Node *head = nullptr;
        const auto emit = [&](const Node &row, bool named) {
            if (!out.empty()) {
                out.emplace_back();
            }
            for (std::size_t c = 0; c < row.children.size(); ++c) {
                StyledLine text;
                if (named && head != nullptr && c < head->children.size()) {
                    for (const auto &span : head->children[c].text) {
                        append(text, span.text, span.style | kBold);
                    }
                    append(text, ": ", kBold);
                }
                for (const auto &span : row.children[c].text) {
                    append(text, span.text, span.style);
                }
                for (auto &line : wrap(text, room, false)) {
                    out.push_back(std::move(line));
                }
            }
        };
        for (const Node &row : node.children) {
            if (head == nullptr && !row.children.empty() && row.children.front().header) {
                head = &row;
            } else {
                emit(row, true);
            }
        }
        if (out.empty() && head != nullptr) {
            emit(*head, false);
        }
        return out;
    }

    const CellWidth &cells_;
};

} // namespace

std::vector<StyledLine> renderMarkdown(const std::string &text, int width, const CellWidth &cells) {
    width = std::max(width, 2);
    Builder builder;
    MD_PARSER parser = {};
    parser.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_NOHTML |
                   MD_FLAG_PERMISSIVEAUTOLINKS;
    parser.enter_block = enterBlock;
    parser.leave_block = leaveBlock;
    parser.enter_span = enterSpan;
    parser.leave_span = leaveSpan;
    parser.text = textPiece;
    const Layout layout(cells);
    Lines out;
    if (md_parse(text.data(), static_cast<MD_SIZE>(text.size()), &parser, &builder) == 0) {
        out = layout.blocks(builder.root.children, width, true);
    }
    if (out.empty()) {
        // Nothing to format, or the parser gave up: the text as it is.
        Node plain;
        plain.kind = Node::Paragraph;
        plain.text = {{clean(text), 0}};
        out = layout.blocks({plain}, width, false);
    }
    return out;
}

} // namespace mcpracktui

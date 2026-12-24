#include "mcpracktui/Paste.h"

#include <sstream>

namespace mcpracktui {

void PasteMode::feed(const char *data, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        const char c = data[i];
        if (c == '\x1b') {
            state_ = State::Escape;
            continue;
        }
        switch (state_) {
        case State::Text:
            break;
        case State::Escape:
            if (c == 'c') { // full reset
                enabled_ = false;
            }
            state_ = c == '[' ? State::Bracket : State::Text;
            break;
        case State::Bracket:
            parameters_.clear();
            state_ = c == '?' ? State::Parameters : State::Text;
            break;
        case State::Parameters:
            if (((c >= '0' && c <= '9') || c == ';') && parameters_.size() < 64) {
                parameters_ += c;
                break;
            }
            if (c == 'h' || c == 'l') {
                std::istringstream list(parameters_);
                std::string item;
                while (std::getline(list, item, ';')) {
                    if (item == "2004") {
                        enabled_ = c == 'h';
                    }
                }
            }
            state_ = State::Text;
            break;
        }
    }
}

std::string pasteBytes(const std::string &text, bool bracketed) {
    std::string out;
    out.reserve(text.size() + 16);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
                continue;
            }
            out += bracketed ? '\r' : ' '; // terminals paste line breaks as CR
        } else if (c == '\t') {
            out += bracketed ? '\t' : ' '; // else it would ask for completion
        } else if (c < 0x20 || c == 0x7F) {
            continue;
        } else if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xA0) {
            ++i; // C1 controls, e.g. the one-byte form of ESC [
        } else {
            out += static_cast<char>(c);
        }
    }
    return bracketed ? "\x1b[200~" + out + "\x1b[201~" : out;
}

} // namespace mcpracktui

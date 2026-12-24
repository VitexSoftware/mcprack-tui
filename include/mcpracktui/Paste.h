#pragma once

#include <cstddef>
#include <string>

// Typing a prompt into an agent's terminal, without any Turbo Vision dependency.
namespace mcpracktui {

// Follows whether the program in a terminal asked for bracketed paste.
class PasteMode {
public:
    // The next piece of the program's output; sequences may be split anywhere.
    void feed(const char *data, std::size_t size);
    bool enabled() const { return enabled_; }

private:
    enum class State { Text, Escape, Bracket, Parameters };

    State state_ = State::Text;
    std::string parameters_;
    bool enabled_ = false;
};

// The bytes that put `text` into the terminal without submitting it. Control
// characters are dropped, so the text cannot end the paste or send keys.
// Without bracketed paste a line break would submit: it becomes a space.
std::string pasteBytes(const std::string &text, bool bracketed);

} // namespace mcpracktui

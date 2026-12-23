#pragma once

#include "mcpracktui/AgentTools.h"
#include "mcpracktui/TV.h"

#include <tvterm/termwnd.h>

#include <string>

namespace mcpracktui {

// A terminal running one coding agent. Alt-End sends every key to the agent
// and gives the keys back to the application.
class AgentWindow : public tvterm::BasicTerminalWindow {
public:
    // Null when the terminal cannot be started; `error` then says why.
    static AgentWindow *open(const TRect &bounds, const Agent &agent, std::string &error);

    bool running() const noexcept { return !isDisconnected(); }

    const char *getTitle(short maxSize) override;
    void handleEvent(TEvent &event) override;
    Boolean valid(ushort command) override;

private:
    AgentWindow(const TRect &bounds, tvterm::TerminalController &terminal, const std::string &label);

    std::string label_;
    std::string title_;
};

// The focused commands of terminal windows stay disabled until one is active.
void disableTerminalCommands();

// The shortcuts shown while a terminal window is focused, holds all input or
// has text selected.
TStatusDef &terminalStatusDefs(TStatusDef &others);

// Lets every terminal window redraw what its agent has written.
void refreshTerminals(TView *receiver);

} // namespace mcpracktui

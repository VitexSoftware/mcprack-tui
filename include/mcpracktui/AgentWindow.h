#pragma once

#include "mcpracktui/AgentTools.h"
#include "mcpracktui/PromptTarget.h"
#include "mcpracktui/Pumped.h"
#include "mcpracktui/TV.h"

#include <tvterm/termwnd.h>

#include <memory>
#include <string>

namespace tvterm {
class TerminalController;
}

namespace mcpracktui {

// A terminal running one coding agent. Alt-End sends every key to the agent
// and gives the keys back to the application.
class AgentWindow : public tvterm::BasicTerminalWindow, public Pumped, public PromptTarget {
public:
    // What the window shares with the threads of its terminal.
    struct Input;

    // Null when the terminal cannot be started; `error` then says why.
    // `number` tells apart several windows of one agent.
    static AgentWindow *open(const TRect &bounds, const Agent &agent, int number, std::string &error);

    const Agent &agent() const { return agent_; }
    int number() const { return number_; }

    void pump() override;
    std::string targetLabel() const override { return label_; }
    std::string agentName() const override { return agent_.label; }
    std::string unready() const override;
    bool sendPrompt(const std::string &text, Done done) override;
    std::string screenText() override;

    bool running() const noexcept { return !isDisconnected(); }

    const char *getTitle(short maxSize) override;
    void handleEvent(TEvent &event) override;
    Boolean valid(ushort command) override;

private:
    AgentWindow(const TRect &bounds, tvterm::TerminalController &terminal, const Agent &agent, int number,
                std::shared_ptr<Input> input);

    void wake();

    tvterm::TerminalController &terminal_; // owned by the base class
    std::shared_ptr<Input> input_;
    Agent agent_;
    int number_;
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

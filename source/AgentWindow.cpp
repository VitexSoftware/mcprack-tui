#define Uses_TStatusDef
#define Uses_TStatusItem
#define Uses_TKeys
#include "mcpracktui/AgentWindow.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <tvterm/consts.h>
#include <tvterm/termctrl.h>
#include <tvterm/vtermemu.h>

#include <cstdlib>
#include <cstring>
#include <vector>

namespace mcpracktui {

namespace {

constexpr ushort hcTerminal = 1;
constexpr ushort hcTerminalGrabbed = 2;
constexpr ushort hcTerminalSelecting = 3;

const tvterm::TVTermConstants kConstants = {
    cmTerminalCheck,  cmTerminalUpdated,      cmTerminalCopy,    cmTerminalCancel,    cmTerminalGrab,
    cmTerminalRelease, cmTerminalStartSelection, hcTerminalGrabbed, hcTerminalSelecting,
};

// VTerm, plus what tells runAgentLauncher() to start the agent.
class AgentFactory final : public tvterm::TerminalEmulatorFactory {
public:
    explicit AgentFactory(const std::string &agent) : agent_(agent) {
        for (const auto &variable : vterm_.getCustomEnvironment()) {
            environment_.push_back(variable);
        }
        if (const char *shell = std::getenv("SHELL")) {
            shell_ = shell;
            environment_.push_back({kAgentShellVariable, shell_.c_str()});
        }
        environment_.push_back({kAgentVariable, agent_.c_str()});
#if defined(__linux__)
        self_ = "/proc/self/exe"; // still valid after an upgrade
#else
        self_ = executablePath();
#endif
        environment_.push_back({"SHELL", self_.c_str()});
    }

    tvterm::TerminalEmulator &create(TPoint size, tvterm::Writer &writer) noexcept override {
        return vterm_.create(size, writer);
    }

    TSpan<const tvterm::EnvironmentVar> getCustomEnvironment() noexcept override {
        return {environment_.data(), environment_.size()};
    }

private:
    tvterm::VTermEmulatorFactory vterm_;
    std::string agent_;
    std::string shell_;
    std::string self_;
    std::vector<tvterm::EnvironmentVar> environment_;
};

std::string lastError;

void keepError(const char *reason) { lastError = reason; }

} // namespace

AgentWindow *AgentWindow::open(const TRect &bounds, const Agent &agent, std::string &error) {
    AgentFactory factory(agent.path);
    auto *terminal = tvterm::TerminalController::create(viewSize(bounds), factory, keepError);
    if (terminal == nullptr) {
        error = lastError;
        return nullptr;
    }
    return new AgentWindow(bounds, *terminal, agent.label);
}

AgentWindow::AgentWindow(const TRect &bounds, tvterm::TerminalController &terminal, const std::string &label)
    : TWindowInit(&tvterm::BasicTerminalWindow::initFrame),
      tvterm::BasicTerminalWindow(bounds, terminal, kConstants), label_(label) {
    helpCtx = hcTerminal;
}

const char *AgentWindow::getTitle(short maxSize) {
    const char *terminal = tvterm::BasicTerminalWindow::getTitle(maxSize);
    std::string text = terminal != nullptr ? terminal : "";
    // tvterm appends its state in English.
    for (const char *state : {" (Disconnected)", " (Input Grab)"}) {
        const std::size_t length = std::strlen(state);
        if (text.size() >= length && text.compare(text.size() - length, length, state) == 0) {
            text.erase(text.size() - length);
        }
    }
    title_ = label_;
    if (!text.empty()) {
        title_ += " - " + text;
    }
    if (!running()) {
        title_ += std::string(" ") + _("(finished, press a key)");
    } else if (helpCtx == hcTerminalGrabbed) {
        title_ += std::string(" ") + _("(all keys)");
    }
    return title_.c_str();
}

void AgentWindow::handleEvent(TEvent &event) {
    if (event.what == evKeyDown && !running() && (state & (sfDragging | sfModal)) == 0) {
        clearEvent(event);
        close(); // destroys this window
        return;
    }
    tvterm::BasicTerminalWindow::handleEvent(event);
}

// Quitting is asked about once, by the application.
Boolean AgentWindow::valid(ushort command) {
    if (command == cmClose && running() &&
        !confirm(std::string(_("The agent is still running. Stop it and close the window?")) + "\n" + label_)) {
        return False;
    }
    return tvterm::BasicTerminalWindow::valid(command);
}

void disableTerminalCommands() {
    TCommandSet commands;
    for (ushort command : kConstants.focusedCmds()) {
        commands += command;
    }
    TView::disableCommands(commands);
}

TStatusDef &terminalStatusDefs(TStatusDef &others) {
    return *new TStatusDef(hcTerminal, hcTerminal) +
           *new TStatusItem(_("~Alt-End~ All keys to agent"), kbAltEnd, cmTerminalGrab) +
           *new TStatusItem(_("~Alt-X~ Exit"), kbAltX, cmQuit) + *new TStatusItem(_("~F10~ Menu"), kbF10, cmMenu) +
           *new TStatusItem(nullptr, kbAltF3, cmClose) + *new TStatusItem(nullptr, kbF5, cmZoom) +
           *new TStatusItem(nullptr, kbF6, cmNext) + *new TStatusDef(hcTerminalGrabbed, hcTerminalGrabbed) +
           *new TStatusItem(_("~Alt-End~ Release keys"), kbAltEnd, cmTerminalRelease) +
           *new TStatusDef(hcTerminalSelecting, hcTerminalSelecting) +
           *new TStatusItem(_("~Ctrl-Ins~ Copy"), kbCtrlIns, cmTerminalCopy) +
           *new TStatusItem(_("~Esc~ Cancel"), kbEsc, cmTerminalCancel) + others;
}

void refreshTerminals(TView *receiver) { message(receiver, evBroadcast, cmTerminalCheck, nullptr); }

} // namespace mcpracktui

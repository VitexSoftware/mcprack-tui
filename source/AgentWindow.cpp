#define Uses_TStatusDef
#define Uses_TStatusItem
#define Uses_TKeys
#include "mcpracktui/AgentWindow.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Paste.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#define Uses_TDrawSurface
#include <tvision/tv.h>

#include <tvterm/consts.h>
#include <tvterm/termctrl.h>
#include <tvterm/termemu.h>
#include <tvterm/vtermemu.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace mcpracktui {

struct AgentWindow::Input {
    std::mutex mutex;
    PasteMode paste;
    bool started = false; // the program has written something
    std::string pending;  // for the terminal
    bool enter = false;   // still to be pressed after the text
    std::chrono::steady_clock::time_point written; // when the text left
};

namespace {

// Agents take an Enter arriving with a paste for a part of it.
constexpr std::chrono::milliseconds kEnterDelay{300};

// The terminal emulator, which also types for us. Its methods run on the
// terminal's threads.
class TypingEmulator final : public tvterm::TerminalEmulator {
public:
    TypingEmulator(tvterm::TerminalEmulator &emulator, tvterm::Writer &writer,
                   std::shared_ptr<AgentWindow::Input> input)
        : emulator_(emulator), writer_(writer), input_(std::move(input)) {
    }
    ~TypingEmulator() override { delete &emulator_; }

    void handleEvent(const tvterm::TerminalEvent &event) noexcept override {
        if (event.type == tvterm::TerminalEventType::KeyDown && event.keyDown.keyCode == 0 &&
            event.keyDown.textLength == 0) {
            // wake(): no key, only a reason to write.
            std::lock_guard<std::mutex> lock(input_->mutex);
            if (!input_->pending.empty()) {
                writer_.write({input_->pending.data(), input_->pending.size()});
                input_->pending.clear();
                input_->written = std::chrono::steady_clock::now();
            }
            return;
        }
        if (event.type == tvterm::TerminalEventType::ClientDataRead) {
            std::lock_guard<std::mutex> lock(input_->mutex);
            input_->started = true;
            input_->paste.feed(event.clientDataRead.data, event.clientDataRead.size);
        }
        emulator_.handleEvent(event);
    }

    void updateState(tvterm::TerminalState &state) noexcept override { emulator_.updateState(state); }

private:
    tvterm::TerminalEmulator &emulator_;
    tvterm::Writer &writer_;
    std::shared_ptr<AgentWindow::Input> input_;
};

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
    AgentFactory(const Agent &agent, std::shared_ptr<AgentWindow::Input> input)
        : agent_(agent.path), extra_(agent.environment), input_(std::move(input)) {
        for (const auto &variable : extra_) {
            environment_.push_back({variable.first.c_str(), variable.second.c_str()});
        }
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
        return *new TypingEmulator(vterm_.create(size, writer), writer, input_);
    }

    TSpan<const tvterm::EnvironmentVar> getCustomEnvironment() noexcept override {
        return {environment_.data(), environment_.size()};
    }

private:
    tvterm::VTermEmulatorFactory vterm_;
    std::string agent_;
    std::vector<std::pair<std::string, std::string>> extra_;
    std::shared_ptr<AgentWindow::Input> input_;
    std::string shell_;
    std::string self_;
    std::vector<tvterm::EnvironmentVar> environment_;
};

std::string lastError;

void keepError(const char *reason) { lastError = reason; }

} // namespace

AgentWindow *AgentWindow::open(const TRect &bounds, const Agent &agent, int number, std::string &error) {
    auto input = std::make_shared<Input>();
    AgentFactory factory(agent, input);
    auto *terminal = tvterm::TerminalController::create(viewSize(bounds), factory, keepError);
    if (terminal == nullptr) {
        error = lastError;
        return nullptr;
    }
    return new AgentWindow(bounds, *terminal, agent, number, std::move(input));
}

AgentWindow::AgentWindow(const TRect &bounds, tvterm::TerminalController &terminal, const Agent &agent, int number,
                         std::shared_ptr<Input> input)
    : TWindowInit(&tvterm::BasicTerminalWindow::initFrame),
      tvterm::BasicTerminalWindow(bounds, terminal, kConstants), terminal_(terminal), input_(std::move(input)),
      agent_(agent), number_(number),
      label_(number > 1 ? agent.label + " #" + std::to_string(number) : agent.label) {
    helpCtx = hcTerminal;
}

std::string AgentWindow::unready() const {
    if (!running()) {
        return _("finished");
    }
    std::lock_guard<std::mutex> lock(input_->mutex);
    if (!input_->started) {
        return _("starting");
    }
    return input_->enter ? _("still typing") : "";
}

bool AgentWindow::sendPrompt(const std::string &text, Done) {
    if (!unready().empty()) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(input_->mutex);
        input_->pending = pasteBytes(text, input_->paste.enabled());
        input_->enter = true;
    }
    wake();
    return true;
}

void AgentWindow::wake() {
    tvterm::TerminalEvent event{};
    event.type = tvterm::TerminalEventType::KeyDown;
    event.keyDown = KeyDownEvent{};
    terminal_.sendEvent(event);
}

void AgentWindow::pump() {
    bool wanted = false;
    {
        std::lock_guard<std::mutex> lock(input_->mutex);
        if (!running()) {
            input_->pending.clear();
            input_->enter = false;
            return;
        }
        if (input_->enter && input_->pending.empty() &&
            std::chrono::steady_clock::now() - input_->written >= kEnterDelay) {
            input_->pending = "\r";
            input_->enter = false;
        }
        wanted = !input_->pending.empty();
    }
    // Repeated until written: the terminal may miss a single wake.
    if (wanted) {
        wake();
    }
}

std::string AgentWindow::screenText() {
    return terminal_.lockState([](tvterm::TerminalState &state) {
        std::string text;
        std::size_t end = 0; // after the last line with something on it
        for (int y = 0; y < state.surface.size.y; ++y) {
            std::string line;
            for (int x = 0; x < state.surface.size.x; ++x) {
                const auto &character = state.surface.at(y, x).character;
                if (character.isWideCharTrail()) {
                    continue;
                }
                const TStringView glyph = character.getText();
                if (glyph.size() == 0 || glyph[0] == '\0') {
                    line += ' ';
                } else {
                    line.append(glyph.data(), glyph.size());
                }
            }
            line.erase(line.find_last_not_of(' ') + 1);
            text += line + "\n";
            if (!line.empty()) {
                end = text.size();
            }
        }
        text.resize(end);
        return text;
    });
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

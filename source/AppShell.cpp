#include "mcpracktui/Benchmark.h"
#include "mcpracktui/AppShell.h"
#include "mcpracktui/AboutView.h"
#include "mcpracktui/AppDeskTop.h"
#include "mcpracktui/AgentWindow.h"
#include "mcpracktui/BroadcastWindow.h"
#include "mcpracktui/ChatWindow.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Handover.h"
#include "mcpracktui/ComparisonsWindow.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/EntityListView.h"
#include "mcpracktui/EntityRegistry.h"
#include "mcpracktui/Operations.h"
#include "mcpracktui/SavedChats.h"
#include "mcpracktui/StatusView.h"
#include "mcpracktui/SyncWindow.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdlib>
#include <set>

namespace mcpracktui {

namespace {

struct EntityCommand {
    ushort command;
    const char *entity;
};

constexpr EntityCommand kEntityCommands[] = {
    {cmOpenCatalog, "catalog"},
    {cmOpenInstances, "instances"},
    {cmOpenRequests, "requests"},
    {cmOpenSkills, "skills"},
    {cmOpenTokens, "tokens"},
    {cmOpenLlmModels, "llm-models"},
    {cmAdminServers, "admin-servers"},
    {cmAdminUsers, "admin-users"},
    {cmAdminRequests, "admin-requests"},
    {cmAdminTemplates, "admin-templates"},
    {cmAdminInstances, "admin-instances"},
    {cmAdminLlmModels, "admin-llm-models"},
    {cmAdminLlmBackends, "admin-llm-backends"},
    {cmAdminAudit, "admin-audit"},
};

// Looked up once; the menu bar is built again after a change of language.
const std::vector<SyncTool> &syncTools() {
    static const std::vector<SyncTool> tools = [] {
        const char *path = std::getenv("PATH");
        auto found = findSyncTools(path != nullptr ? path : "");
        found.resize(std::min<std::size_t>(found.size(), cmSyncLast - cmSyncFirst + 1));
        return found;
    }();
    return tools;
}

const std::vector<Agent> &agents() {
    static const std::vector<Agent> found = [] {
        const char *path = std::getenv("PATH");
        return findAgents(path != nullptr ? path : "");
    }();
    return found;
}

} // namespace

McprackApp::McprackApp(const Settings &settings)
    : TProgInit(&McprackApp::initStatusLine, &McprackApp::initMenuBar, &McprackApp::initDeskTop) {
    statusLine_ = static_cast<AppStatusLine *>(statusLine);
    client_.configure(settings);
    envFile_ = settings.explicitFile;
    client_.setRequestObserver([this](const std::string &request) {
        lastRequest_ = request;
        updateStatusLine();
        TScreen::flushScreen(); // visible during a blocking request too
    });
    registerEntities();
    disableTerminalCommands();
    updateStatusLine();
}

McprackApp::~McprackApp() {
    // While the members are alive: chats keep their partial answers and a
    // running synchronisation is stopped.
    broadcaster_.cancelAll();
    for (TWindow *w : windows()) {
        if (dynamic_cast<Pumped *>(w) != nullptr) {
            destroy(w);
        }
    }
}

TMenuBar *McprackApp::initMenuBar(TRect r) {
    r.b.y = r.a.y + 1;
    TSubMenu &app = *new TSubMenu(_("~M~CPrack"), kbAltM) +
                    *new TMenuItem(_("~S~tatus"), cmShowStatus, kbAltI, hcNoContext, "Alt-I") +
                    *new TMenuItem(_("~C~onnection..."), cmConnection, kbNoKey) + newLine() +
                    *new TMenuItem(_("E~x~it"), cmQuit, kbAltX, hcNoContext, "Alt-X");
    TSubMenu &catalog = *new TSubMenu(_("~C~atalog"), kbNoKey) +
                        *new TMenuItem(_("MCP ~s~ervers"), cmOpenCatalog, kbNoKey) +
                        *new TMenuItem(_("Private ~i~nstances"), cmOpenInstances, kbNoKey) +
                        *new TMenuItem(_("Access ~r~equests"), cmOpenRequests, kbNoKey) +
                        *new TMenuItem(_("Agent S~k~ills"), cmOpenSkills, kbNoKey) + newLine() +
                        *new TMenuItem(_("~C~lient configuration..."), cmOpenClientConfig, kbNoKey) +
                        *new TMenuItem(_("API ~t~okens"), cmOpenTokens, kbNoKey);
    TSubMenu &llm = *new TSubMenu(_("~L~LM"), kbNoKey) +
                    *new TMenuItem(_("~N~ew chat"), cmNewChat, kbNoKey) +
                    *new TMenuItem(_("Saved c~h~ats..."), cmSavedChats, kbNoKey) +
                    *new TMenuItem(_("MCP server ~g~roup..."), cmChatGroup, kbNoKey) +
                    *new TMenuItem(_("~A~llow the tool call"), cmChatAllow, kbNoKey) +
                    *new TMenuItem(_("~D~eny the tool call"), cmChatDeny, kbNoKey) +
                    *new TMenuItem(_("Save ~f~iles from the answer"), cmChatArtifacts, kbNoKey) +
                    *new TMenuItem(_("Formatted / source te~x~t"), cmChatSource, kbNoKey, hcNoContext, "F4") +
                    newLine() +
                    *new TMenuItem(_("~M~odels"), cmOpenLlmModels, kbNoKey) +
                    *new TMenuItem(_("My ~u~sage..."), cmOpenLlmUsage, kbNoKey) + newLine() +
                    *new TMenuItem(_("Shared ~p~rompt..."), cmBroadcast, kbNoKey) +
                    *new TMenuItem(_("Model ~b~enchmark..."), cmBenchmark, kbNoKey) +
                    *new TMenuItem(_("Benchmark ~r~esults..."), cmBenchmarkResults, kbNoKey) +
                    *new TMenuItem(_("Compare run~s~..."), cmCompareRuns, kbNoKey) +
                    *new TMenuItem(_("Han~d~ results to a window..."), cmHandover, kbNoKey) +
                    *new TMenuItem(_("Sa~v~ed files..."), cmSavedFiles, kbNoKey);
    TSubMenu &admin = *new TSubMenu(_("~A~dministration"), kbNoKey) +
                      *new TMenuItem(_("~S~ervers"), cmAdminServers, kbNoKey) +
                      *new TMenuItem(_("~U~sers"), cmAdminUsers, kbNoKey) +
                      *new TMenuItem(_("Access ~r~equests"), cmAdminRequests, kbNoKey) +
                      *new TMenuItem(_("~T~emplates"), cmAdminTemplates, kbNoKey) +
                      *new TMenuItem(_("Private ~i~nstances"), cmAdminInstances, kbNoKey) + newLine() +
                      *new TMenuItem(_("LLM ~m~odels"), cmAdminLlmModels, kbNoKey) +
                      *new TMenuItem(_("LLM ~b~ackends"), cmAdminLlmBackends, kbNoKey) +
                      *new TMenuItem(_("LLM usa~g~e..."), cmAdminLlmUsage, kbNoKey) + newLine() +
                      *new TMenuItem(_("~A~udit log"), cmAdminAudit, kbNoKey);
    TSubMenu &window = *new TSubMenu(_("~W~indow"), kbNoKey) + *new TMenuItem(_("~T~ile"), cmTile, kbNoKey) +
                       *new TMenuItem(_("C~a~scade"), cmCascade, kbNoKey) +
                       *new TMenuItem(_("~M~inimize all"), cmMinimizeAll, kbNoKey) +
                       *new TMenuItem(_("~R~estore"), cmRestoreWindows, kbNoKey) + newLine() +
                       *new TMenuItem(_("~N~ext"), cmNext, kbF6, hcNoContext, "F6") +
                       *new TMenuItem(_("~Z~oom"), cmZoom, kbF5, hcNoContext, "F5") +
                       *new TMenuItem(_("~C~lose"), cmClose, kbAltF3, hcNoContext, "Alt-F3") +
                       *new TMenuItem(_("Close a~l~l"), cmCloseWindows, kbNoKey);
    TSubMenu &help = *new TSubMenu(_("~H~elp"), kbNoKey) +
                     *new TMenuItem(_("~A~bout"), cmShowAbout, kbF1, hcNoContext, "F1") + newLine() +
                     *new TMenuItem(_("Language: ~S~ystem"), cmLangSystem, kbNoKey) +
                     *new TMenuItem("~E~nglish", cmLangEnglish, kbNoKey) +
                     *new TMenuItem("~Č~eština", cmLangCzech, kbNoKey);
    TSubMenu &bar = app + catalog + llm;
    if (!syncTools().empty()) {
        std::vector<std::string> labels;
        for (const auto &tool : syncTools()) {
            labels.push_back(tool.label);
        }
        labels = withHotKeys(labels);
        TSubMenu &sync = *new TSubMenu(_("~S~ync"), kbNoKey);
        for (std::size_t i = 0; i < labels.size(); ++i) {
            sync + *new TMenuItem(labels[i], static_cast<ushort>(cmSyncFirst + i), kbNoKey);
        }
        bar + sync;
    }
    if (!agents().empty()) {
        std::vector<std::string> labels;
        for (const auto &agent : agents()) {
            labels.push_back(agent.label);
        }
        labels = withHotKeys(labels);
        TSubMenu &menu = *new TSubMenu(_("A~g~ents"), kbNoKey);
        for (std::size_t i = 0; i < labels.size(); ++i) {
            menu + *new TMenuItem(labels[i], static_cast<ushort>(cmAgentFirst + i), kbNoKey);
        }
        bar + menu;
    }
    bar + admin + window + help;
    return new TMenuBar(r, app);
}

TStatusLine *McprackApp::initStatusLine(TRect r) {
    r.a.y = r.b.y - 1;
    TStatusDef &general = *new TStatusDef(0, 0xFFFF) + *new TStatusItem(_("~Alt-X~ Exit"), kbAltX, cmQuit) +
                          *new TStatusItem(_("~F10~ Menu"), kbF10, cmMenu) +
                          *new TStatusItem(_("~F2~ Actions"), kbNoKey, cmEntityActionsMenu) +
                          *new TStatusItem(nullptr, kbAltF3, cmClose) + *new TStatusItem(nullptr, kbF5, cmZoom) +
                          *new TStatusItem(nullptr, kbF6, cmNext);
    return new AppStatusLine(r, terminalStatusDefs(general));
}

TDeskTop *McprackApp::initDeskTop(TRect r) {
    ++r.a.y; // the menu bar
    --r.b.y; // the status line
    return new AppDeskTop(r);
}

void McprackApp::updateStatusLine() {
    statusLine_->setInstance(instanceName(client_.settings().url));
    statusLine_->setActivity(lastRequest_);
}

// TGroup::execView() restores the command set when a dialog closes, which
// would undo a change made while it was open. So idle() repeats this.
void McprackApp::applyAdmin() {
    if (commandEnabled(cmAdminFirst) == (admin_ ? True : False)) {
        return;
    }
    TCommandSet commands;
    for (ushort c = cmAdminFirst; c <= cmAdminLast; ++c) {
        commands += c;
    }
    if (admin_) {
        enableCommands(commands);
    } else {
        disableCommands(commands);
    }
}

void McprackApp::openStatus() {
    const ushort result = runDialog(new StatusView(client_, queue_, [this](const ApiResponse &me) {
        admin_ = me.ok && jsonToBool(me.data, "is_admin");
    }));
    if (result == cmConnection) {
        openConnection();
    }
}

void McprackApp::openConnection() {
    const std::string url = client_.settings().url;
    if (!editConnection(client_)) {
        return;
    }
    if (client_.settings().url != url) {
        closeWindows(false); // they show rows of the other instance
    }
    admin_ = false;
    updateStatusLine();
    openStatus();
}

void McprackApp::openEntity(const std::string &id) {
    const EntityDef *def = findEntity(id);
    if (def == nullptr) {
        return;
    }
    deskTop->insert(new EntityListView(nextWindowBounds(), client_, queue_, *def));
}

TRect McprackApp::nextWindowBounds() {
    TRect r = deskTop->getExtent();
    const int shift = windows().empty() ? (opened_ = 0) : ++opened_ % 5;
    r.a.x += shift;
    r.a.y += shift;
    return r;
}

void McprackApp::openChat(Conversation conversation) {
    if (!conversation.id.empty()) {
        // Two windows of one conversation would overwrite each other's file.
        for (TWindow *w : windows()) {
            auto *chat = dynamic_cast<ChatWindow *>(w);
            if (chat != nullptr && chat->conversationId() == conversation.id) {
                chat->select();
                return;
            }
        }
    }
    deskTop->insert(new ChatWindow(nextWindowBounds(), client_, std::move(conversation)));
}

// A new chat with every model next to the shared prompt, ready for one
// assignment to all of them.
void McprackApp::openChats(const std::vector<std::string> &models) {
    std::vector<ChatWindow *> chats;
    for (const auto &model : models) {
        Conversation conversation;
        conversation.model = model;
        auto *chat = new ChatWindow(nextWindowBounds(), client_, std::move(conversation));
        deskTop->insert(chat);
        chats.push_back(chat);
    }
    openBroadcast();
    BroadcastWindow *prompt = broadcastWindow();
    if (prompt == nullptr) {
        return;
    }
    prompt->setTargets(targets());

    // The prompt at the right, on a narrow terminal at the bottom.
    TRect area = deskTop->getExtent();
    TRect side = area;
    if (area.b.x - area.a.x >= 120) {
        side.a.x = area.b.x - std::max(60, (area.b.x - area.a.x) * 2 / 5);
        area.b.x = side.a.x;
    } else {
        side.a.y = area.b.y - std::max(12, (area.b.y - area.a.y) * 2 / 5);
        area.b.y = side.a.y;
    }
    const std::vector<GridCell> cells =
        gridCells(area.b.x - area.a.x, area.b.y - area.a.y, static_cast<int>(chats.size()));
    if (cells.empty()) {
        return; // too many for the screen: they stay cascaded
    }
    prompt->locate(side);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const GridCell &c = cells[i];
        TRect r(area.a.x + c.x, area.a.y + c.y, area.a.x + c.x + c.width, area.a.y + c.y + c.height);
        chats[i]->locate(r);
    }
}

void McprackApp::openSavedChats() {
    const ChatStore store(client_.settings().url);
    const auto closeChat = [this](const std::string &id) {
        for (TWindow *w : windows()) {
            auto *chat = dynamic_cast<ChatWindow *>(w);
            if (chat != nullptr && chat->conversationId() == id) {
                chat->discard();
            }
        }
    };
    Conversation chosen;
    const bool picked = pickSavedChat(store, closeChat, chosen);
    // Only now: the dialog gives the focus back to the window that had it.
    for (TWindow *w : windows()) {
        auto *chat = dynamic_cast<ChatWindow *>(w);
        if (chat != nullptr && chat->discarded()) {
            TObject::destroy(chat);
        }
    }
    if (picked) {
        openChat(std::move(chosen));
    }
}

bool McprackApp::syncIdle() {
    for (TWindow *w : windows()) {
        auto *sync = dynamic_cast<SyncWindow *>(w);
        if (sync != nullptr && sync->running()) {
            sync->select();
            showInfo(_("A synchronisation is running. Wait for it or stop it."));
            return false;
        }
    }
    return true;
}

void McprackApp::closeFinishedSyncs() {
    for (TWindow *w : windows()) {
        auto *sync = dynamic_cast<SyncWindow *>(w);
        if (sync != nullptr && !sync->running()) {
            w->close();
        }
    }
}

SyncWindow *McprackApp::startSync(const SyncTool &tool, std::string &error) {
    closeFinishedSyncs();
    const Settings &settings = client_.settings();
    auto *window = new SyncWindow(nextWindowBounds(), tool);
    deskTop->insert(window);
    error = window->start(tool, {settings.url, settings.token, settings.allowInsecure});
    if (!error.empty()) {
        window->close();
        return nullptr;
    }
    return window;
}

void McprackApp::runSync(std::size_t index) {
    if (index >= syncTools().size() || !syncIdle()) {
        return;
    }
    const SyncTool &tool = syncTools()[index];
    const Settings &settings = client_.settings();
    const std::string invalid = validateSettings(settings);
    if (!invalid.empty()) {
        showError(invalid);
        return;
    }
    std::string question = std::string(_("Synchronise the client with this instance?")) + "\n" + tool.label +
                           " <- " + settings.url + "\n" + _("The tool gets the API token of this application.");
    if (envFile_) {
        question += std::string("\n") +
                    _("Its hourly timer still uses client.env and will switch the client back.");
    }
    if (!confirm(question)) {
        return;
    }
    std::string error;
    if (startSync(tool, error) == nullptr) {
        showError(error);
    }
}

void McprackApp::openAgent(std::size_t index) {
    if (index >= agents().size()) {
        return;
    }
    const Agent &agent = agents()[index];
    const SyncTool *tool = syncToolFor(agent, syncTools());
    if (tool == nullptr) {
        offerUnprepared(index, std::string(_("The tool which configures the agent is not installed:")) +
                                   " mcprack-sync-" + agent.name);
        return;
    }
    if (!syncIdle()) {
        return;
    }
    const Settings &settings = client_.settings();
    const std::string invalid = validateSettings(settings);
    if (!invalid.empty()) {
        offerUnprepared(index, invalid);
        return;
    }
    const ApiResponse me = client_.request({"GET", "/me/agent", nullptr, false});
    // An older mcprack has no such address; the tool may still work with it.
    if (!me.ok && me.status != 404) {
        offerUnprepared(index, me.error);
        return;
    }
    if (me.ok && relayRefuses(agent, me.data)) {
        offerUnprepared(index, std::string(_("The API token has no scope proxy:access, so the agent could not use "
                                             "the MCP servers. Create a token with the preset \"Terminal "
                                             "application\" and save it under Connection.")) +
                                   "\n" + settings.url + "/account/tokens");
        return;
    }
    if (envFile_ &&
        !confirm(std::string(_("Synchronise the client with this instance?")) + "\n" + tool->label + " <- " +
                 settings.url + "\n" + _("Its hourly timer still uses client.env and will switch the client back."))) {
        offerUnprepared(index, _("The agent was not synchronised."));
        return;
    }
    const auto relay = me.data.is_object() ? me.data.find("relay") : me.data.end();
    claudeSignIn_ = relay != me.data.end() && relay->is_object() && relay->value("auth", nlohmann::json()) == "bearer";
    std::string error;
    SyncWindow *window = startSync(*tool, error);
    if (window == nullptr) {
        offerUnprepared(index, error);
        return;
    }
    window->onDone([this, index](int exitCode) {
        deferred_ = [this, index, exitCode] { agentSynchronised(index, exitCode); };
    });
}

void McprackApp::agentSynchronised(std::size_t index, int exitCode) {
    if (exitCode != 0) {
        offerUnprepared(index, _("The synchronisation failed; see its window."));
        return;
    }
    closeFinishedSyncs();
    openAgentWindow(index);
    if (agents()[index].name == "claude" && claudeSignIn_ && !claudeSignInShown_) {
        claudeSignInShown_ = true;
        showInfo(_("This instance uses OAuth. In Claude Code, type /mcp to sign in to the MCP servers."));
    }
}

void McprackApp::offerUnprepared(std::size_t index, const std::string &reason) {
    if (confirm(reason + "\n" + _("Start the agent without preparation?"))) {
        openAgentWindow(index);
    }
}

void McprackApp::openAgentWindow(std::size_t index) {
    const Agent &agent = agents()[index];
    // The lowest number no open window of this agent has.
    std::set<int> used;
    for (TWindow *w : windows()) {
        auto *other = dynamic_cast<AgentWindow *>(w);
        if (other != nullptr && other->agent().path == agent.path) {
            used.insert(other->number());
        }
    }
    int number = 1;
    while (used.count(number) != 0) {
        ++number;
    }
    AgentWindow *window = newAgent(nextWindowBounds(), agent, number);
    if (window != nullptr) {
        deskTop->insert(window);
    }
}

AgentWindow *McprackApp::newAgent(const TRect &bounds, const Agent &agent, int number) {
    std::string error;
    AgentWindow *window = AgentWindow::open(bounds, agent, number, error);
    if (window == nullptr) {
        showError(error);
    }
    return window;
}

BroadcastWindow *McprackApp::broadcastWindow() const {
    for (TWindow *w : windows()) {
        if (auto *found = dynamic_cast<BroadcastWindow *>(w)) {
            return found;
        }
    }
    return nullptr;
}

PromptTarget *McprackApp::findTarget(int id) const {
    for (TWindow *w : windows()) {
        auto *target = dynamic_cast<PromptTarget *>(w);
        if (target != nullptr && target->targetId() == id) {
            return target;
        }
    }
    return nullptr;
}

// In the order the windows were opened; z-order changes with the focus.
std::vector<std::pair<int, std::string>> McprackApp::targets() const {
    std::vector<std::pair<int, std::string>> found;
    for (TWindow *w : windows()) {
        auto *agent = dynamic_cast<AgentWindow *>(w);
        if (agent != nullptr && !agent->agent().prompted) {
            continue; // a tool, not something to talk to
        }
        if (auto *target = dynamic_cast<PromptTarget *>(w)) {
            found.emplace_back(target->targetId(), target->targetLabel());
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string *> labels;
    for (auto &target : found) {
        labels.push_back(&target.second);
    }
    numberDuplicates(labels);
    return found;
}

void McprackApp::openBroadcast() {
    BroadcastWindow *window = broadcastWindow();
    if (window == nullptr) {
        TRect r = deskTop->getExtent();
        r.a.x = std::max(r.a.x, r.b.x - std::max(60, (r.b.x - r.a.x) * 2 / 5));
        window = new BroadcastWindow(r);
        window->setTargets(targets());
        deskTop->insert(window);
    }
    // Minimized with the others: it has no room to type in.
    const auto saved = std::find_if(minimized_.begin(), minimized_.end(),
                                    [window](const std::pair<TWindow *, TRect> &m) { return m.first == window; });
    if (saved != minimized_.end()) {
        TRect r = saved->second;
        window->locate(r);
        minimized_.erase(saved);
    }
    window->select();
    window->focusPrompt();
}

void McprackApp::sendBroadcast() {
    BroadcastWindow *window = broadcastWindow();
    if (window == nullptr) {
        return;
    }
    window->setTargets(targets());
    const std::string prompt = window->prompt();
    const std::vector<int> ids = window->checkedIds();
    if (ids.empty()) {
        window->setStatus(_("Nothing is checked."));
        return;
    }
    if (prompt.empty()) {
        window->setStatus(_("Write the prompt first."));
        return;
    }
    const BroadcastReport report =
        broadcaster_.send(ComparisonStore(client_.settings().url), prompt, ids, window->sequential());
    std::string status = std::string(_("sent")) + ": " + std::to_string(report.sent);
    if (report.queued > 0) {
        status += std::string(", ") + _("waiting") + ": " + std::to_string(report.queued);
    }
    if (!report.skipped.empty()) {
        status += std::string(", ") + _("skipped") + ": " + std::to_string(report.skipped.size()) + " (" +
                  report.skipped.front() + (report.skipped.size() > 1 ? ", ..." : "") + ")";
    }
    window->setStatus(status);
    if (report.sent + report.queued > 0) {
        window->clearPrompt();
    }
    if (!report.error.empty()) {
        showError(std::string(_("The result record could not be saved:")) + " " + report.error);
    }
}

void McprackApp::handOver() {
    Handover handover;
    if (!prepareHandover(client_, targets(), handover)) {
        return;
    }
    PromptTarget *target = findTarget(handover.target);
    if (target == nullptr) {
        showError(_("The window has been closed."));
        return;
    }
    const std::string why = target->unready();
    bool sent = false;
    if (why.empty()) {
        if (dynamic_cast<ChatWindow *>(target) != nullptr) {
            const int id = handover.target;
            const std::string folder = handover.folder;
            sent = target->sendPrompt(chatPrompt(handover), [this, id, folder](const RunOutcome &outcome) {
                auto *chat = dynamic_cast<ChatWindow *>(findTarget(id));
                if (chat != nullptr && outcome.error.empty()) {
                    chat->saveAnswerFiles(folder);
                }
            });
        } else {
            sent = target->sendPrompt(agentPrompt(handover), [](const RunOutcome &) {});
        }
    }
    if (!sent) {
        showError(std::string(_("The window cannot take a prompt now:")) + " " +
                  (why.empty() ? std::string(_("unknown reason")) : why) + "\n" + handover.directory);
        return;
    }
    if (auto *window = dynamic_cast<TWindow *>(target)) {
        window->select();
    }
}

void McprackApp::openResults() {
    showComparisons(ComparisonStore(client_.settings().url), [this](const std::string &serial) {
        for (TWindow *w : windows()) {
            auto *target = dynamic_cast<PromptTarget *>(w);
            if (target != nullptr && target->targetSerial() == serial) {
                return target->screenText();
            }
        }
        return std::string();
    });
}

// Restarts the checked agents and starts new conversations in checked chats.
void McprackApp::resetTargets() {
    BroadcastWindow *broadcast = broadcastWindow();
    if (broadcast == nullptr) {
        return;
    }
    broadcast->setTargets(targets());
    const std::vector<int> ids = broadcast->checkedIds();
    if (ids.empty()) {
        broadcast->setStatus(_("Nothing is checked."));
        return;
    }
    std::string question = _("Restart these agents and start new chats?");
    std::size_t listed = 0;
    for (int id : ids) {
        const PromptTarget *target = findTarget(id);
        if (target != nullptr && listed < 6) {
            question += "\n" + fit(sanitize(target->targetLabel()), 40);
            ++listed;
        }
    }
    if (ids.size() > listed) {
        question += "\n+ " + std::to_string(ids.size() - listed);
    }
    if (!confirm(question)) {
        return;
    }
    int done = 0;
    for (int id : ids) {
        broadcaster_.cancel(id);
        PromptTarget *target = findTarget(id);
        if (auto *chat = dynamic_cast<ChatWindow *>(target)) {
            chat->reset();
            ++done;
            continue;
        }
        auto *old = dynamic_cast<AgentWindow *>(target);
        if (old == nullptr) {
            continue;
        }
        // A minimized terminal has no room: start it in its full size.
        const TRect shown = old->getBounds();
        auto saved = std::find_if(minimized_.begin(), minimized_.end(),
                                  [old](const std::pair<TWindow *, TRect> &m) { return m.first == old; });
        const bool minimized = saved != minimized_.end() && shown.b.y - shown.a.y <= 2;
        // The new process first: when it cannot start, the old one stays.
        AgentWindow *fresh = newAgent(minimized ? saved->second : shown, old->agent(), old->number());
        if (fresh == nullptr) {
            continue;
        }
        fresh->setTargetId(id);
        deskTop->insertBefore(fresh, old);
        if (minimized) {
            TRect r = shown;
            fresh->locate(r);
        }
        if (saved != minimized_.end()) {
            saved->first = fresh;
        }
        destroy(old);
        ++done;
    }
    broadcast->select();
    broadcast->focusPrompt();
    broadcast->setStatus(std::string(_("reset")) + ": " + std::to_string(done));
}

Boolean McprackApp::valid(ushort command) {
    if (command == cmQuit) {
        const auto open = windows();
        const bool running = std::any_of(open.begin(), open.end(), [](TWindow *w) {
            auto *agent = dynamic_cast<AgentWindow *>(w);
            return agent != nullptr && agent->running();
        });
        if (running && !confirm(_("Agents are still running. Stop them and quit?"))) {
            return False;
        }
    }
    return TApplication::valid(command);
}

void McprackApp::setLanguageAndReload(const std::string &language) {
    setLanguage(language);
    registerEntities();

    const TRect menuBounds = menuBar->getBounds();
    destroy(menuBar);
    menuBar = initMenuBar(menuBounds);
    insert(menuBar);

    TRect lineBounds = statusLine->getBounds();
    destroy(statusLine);
    statusLine = initStatusLine(lineBounds);
    statusLine_ = static_cast<AppStatusLine *>(statusLine);
    insert(statusLine);
    updateStatusLine();
}

std::vector<TWindow *> McprackApp::windows() const {
    std::vector<TWindow *> found;
    TView *const first = deskTop->first();
    for (TView *v = first; v != nullptr; v = v->nextView()) {
        if (auto *w = dynamic_cast<TWindow *>(v)) {
            found.push_back(w);
        }
    }
    return found;
}

void McprackApp::minimizeAll() {
    restoreWindows();
    for (TWindow *w : windows()) {
        TRect r = w->getBounds();
        minimized_.emplace_back(w, r);
        r.b.y = r.a.y + 2;
        w->locate(r);
    }
}

void McprackApp::restoreWindows() {
    const auto open = windows();
    for (auto &m : minimized_) {
        if (std::find(open.begin(), open.end(), m.first) != open.end()) { // not closed meanwhile
            m.first->locate(m.second);
        }
    }
    minimized_.clear();
}

void McprackApp::closeWindows(bool agentsToo) {
    minimized_.clear();
    for (TWindow *w : windows()) {
        // The shared prompt is tied to no instance.
        if (agentsToo ||
            (dynamic_cast<AgentWindow *>(w) == nullptr && dynamic_cast<BroadcastWindow *>(w) == nullptr)) {
            w->close();
        }
    }
}

void McprackApp::handleEvent(TEvent &event) {
    TApplication::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    const ushort command = event.message.command;
    if (command >= cmSyncFirst && command <= cmSyncLast) {
        clearEvent(event);
        runSync(command - cmSyncFirst);
        return;
    }
    if (command >= cmAgentFirst && command <= cmAgentLast) {
        clearEvent(event);
        openAgent(command - cmAgentFirst);
        return;
    }
    for (const auto &e : kEntityCommands) {
        if (e.command == command) {
            clearEvent(event);
            openEntity(e.entity);
            return;
        }
    }
    switch (command) {
    case cmBroadcast:
        openBroadcast();
        break;
    case cmBroadcastSend:
        sendBroadcast();
        break;
    case cmBroadcastReset:
        resetTargets();
        break;
    case cmBroadcastResults:
        openResults();
        break;
    case cmBenchmark: {
        Agent job;
        if (prepareBenchmark(client_, job)) {
            AgentWindow *window = newAgent(deskTop->getExtent(), job, 1);
            if (window != nullptr) {
                deskTop->insert(window);
            }
        }
        break;
    }
    case cmBenchmarkResults:
        showBenchmarkResults(client_);
        break;
    case cmCompareRuns:
        showBenchmarkComparison(client_);
        break;
    case cmHandover:
        handOver();
        break;
    case cmSavedFiles:
        showSavedFiles(client_);
        break;
    case cmNewChat:
        openChat({});
        break;
    case cmChatWithModel: {
        Conversation conversation;
        conversation.model = *static_cast<const std::string *>(event.message.infoPtr);
        openChat(std::move(conversation));
        break;
    }
    case cmChatWithModels:
        openChats(*static_cast<const std::vector<std::string> *>(event.message.infoPtr));
        break;
    case cmSavedChats:
        openSavedChats();
        break;
    case cmShowStatus:
        openStatus();
        break;
    case cmShowAbout:
        runDialog(new AboutView());
        break;
    case cmConnection:
        openConnection();
        break;
    case cmOpenClientConfig:
        showClientConfig(client_, "/me/config/");
        break;
    case cmOpenLlmUsage:
        showLlmUsage(client_, false);
        break;
    case cmAdminLlmUsage:
        showLlmUsage(client_, true);
        break;
    case cmMinimizeAll:
        minimizeAll();
        break;
    case cmRestoreWindows:
        restoreWindows();
        break;
    case cmCloseWindows:
        closeWindows(true);
        break;
    case cmLangSystem:
        setLanguageAndReload("");
        break;
    case cmLangEnglish:
        setLanguageAndReload("en");
        break;
    case cmLangCzech:
        setLanguageAndReload("cs");
        break;
    default:
        return;
    }
    clearEvent(event);
}

void McprackApp::idle() {
    applyAdmin();
    TApplication::idle();
    queue_.pump();
    refreshTerminals(this);
    for (TWindow *w : windows()) {
        if (auto *pumped = dynamic_cast<Pumped *>(w)) {
            pumped->pump();
        }
    }
    broadcaster_.pump();
    // A dialog or an open menu runs its own loop, which also comes here.
    if (deferred_ && TopView() == this) {
        const auto action = std::move(deferred_);
        deferred_ = nullptr;
        action();
    }
    if (BroadcastWindow *broadcast = broadcastWindow()) {
        broadcast->setTargets(targets());
    }
    if (!queue_.busy() && !lastRequest_.empty()) {
        lastRequest_.clear();
        updateStatusLine();
    }
    if (starting_) {
        starting_ = false;
        if (validateSettings(client_.settings()).empty()) {
            openStatus();
        } else {
            openConnection();
        }
    }
}

} // namespace mcpracktui

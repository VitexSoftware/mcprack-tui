#include "mcpracktui/AppShell.h"
#include "mcpracktui/AboutView.h"
#include "mcpracktui/AgentWindow.h"
#include "mcpracktui/ChatWindow.h"
#include "mcpracktui/Commands.h"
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
                    *new TMenuItem(_("Saved c~h~ats..."), cmSavedChats, kbNoKey) + newLine() +
                    *new TMenuItem(_("~M~odels"), cmOpenLlmModels, kbNoKey) +
                    *new TMenuItem(_("My ~u~sage..."), cmOpenLlmUsage, kbNoKey);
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

void McprackApp::runSync(std::size_t index) {
    if (index >= syncTools().size()) {
        return;
    }
    const SyncTool &tool = syncTools()[index];
    for (TWindow *w : windows()) {
        auto *sync = dynamic_cast<SyncWindow *>(w);
        if (sync != nullptr && sync->running()) {
            sync->select();
            showInfo(_("A synchronisation is running. Wait for it or stop it."));
            return;
        }
    }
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
    for (TWindow *w : windows()) {
        if (dynamic_cast<SyncWindow *>(w) != nullptr) {
            w->close(); // the finished one
        }
    }
    auto *window = new SyncWindow(nextWindowBounds(), tool);
    deskTop->insert(window);
    const std::string error = window->start(tool, {settings.url, settings.token, settings.allowInsecure});
    if (!error.empty()) {
        window->close();
        showError(error);
    }
}

void McprackApp::openAgent(std::size_t index) {
    if (index >= agents().size()) {
        return;
    }
    std::string error;
    AgentWindow *window = AgentWindow::open(nextWindowBounds(), agents()[index], error);
    if (window == nullptr) {
        showError(error);
        return;
    }
    deskTop->insert(window);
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
        if (agentsToo || dynamic_cast<AgentWindow *>(w) == nullptr) {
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
    case cmNewChat:
        openChat({});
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

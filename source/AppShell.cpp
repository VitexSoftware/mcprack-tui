#include "mcpracktui/AppShell.h"
#include "mcpracktui/AboutView.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/EntityListView.h"
#include "mcpracktui/EntityRegistry.h"
#include "mcpracktui/Operations.h"
#include "mcpracktui/StatusView.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>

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

} // namespace

McprackApp::McprackApp(const Settings &settings)
    : TProgInit(&McprackApp::initStatusLine, &McprackApp::initMenuBar, &McprackApp::initDeskTop) {
    statusLine_ = static_cast<AppStatusLine *>(statusLine);
    client_.configure(settings);
    client_.setRequestObserver([this](const std::string &request) {
        lastRequest_ = request;
        updateStatusLine();
        TScreen::flushScreen(); // visible during a blocking request too
    });
    registerEntities();
    updateStatusLine();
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
    return new TMenuBar(r, app + catalog + llm + admin + window + help);
}

TStatusLine *McprackApp::initStatusLine(TRect r) {
    r.a.y = r.b.y - 1;
    return new AppStatusLine(r, *new TStatusDef(0, 0xFFFF) + *new TStatusItem(_("~Alt-X~ Exit"), kbAltX, cmQuit) +
                                    *new TStatusItem(_("~F10~ Menu"), kbF10, cmMenu) +
                                    *new TStatusItem(_("~F2~ Actions"), kbNoKey, cmEntityActionsMenu) +
                                    *new TStatusItem(nullptr, kbAltF3, cmClose) +
                                    *new TStatusItem(nullptr, kbF5, cmZoom) + *new TStatusItem(nullptr, kbF6, cmNext));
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
        closeWindows(); // they show rows of the other instance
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
    TRect r = deskTop->getExtent();
    const int shift = windows().empty() ? (opened_ = 0) : ++opened_ % 5;
    r.a.x += shift;
    r.a.y += shift;
    deskTop->insert(new EntityListView(r, client_, queue_, *def));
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

void McprackApp::closeWindows() {
    minimized_.clear();
    for (TWindow *w : windows()) {
        w->close();
    }
}

void McprackApp::handleEvent(TEvent &event) {
    TApplication::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    const ushort command = event.message.command;
    for (const auto &e : kEntityCommands) {
        if (e.command == command) {
            clearEvent(event);
            openEntity(e.entity);
            return;
        }
    }
    switch (command) {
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
        closeWindows();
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

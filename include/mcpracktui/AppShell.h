#pragma once

#include "mcpracktui/TV.h"
#include "mcpracktui/AgentTools.h"
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/AppStatusLine.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/Comparison.h"
#include "mcpracktui/SyncTools.h"

#include <functional>
#include <string>
#include <vector>

namespace mcpracktui {

class AgentWindow;
class BroadcastWindow;
class SyncWindow;

class McprackApp : public TApplication {
public:
    explicit McprackApp(const Settings &settings);
    ~McprackApp() override;

    static TMenuBar *initMenuBar(TRect r);
    static TStatusLine *initStatusLine(TRect r);
    static TDeskTop *initDeskTop(TRect r);

    void handleEvent(TEvent &event) override;
    void idle() override;
    Boolean valid(ushort command) override;

private:
    void openStatus();
    void openConnection();
    void openEntity(const std::string &id);
    TRect nextWindowBounds();
    void openChat(Conversation conversation);
    void openChats(const std::vector<std::string> &models);
    void openSavedChats();
    void runSync(std::size_t index);
    // Synchronises the agent's configuration, then opens its window.
    void openAgent(std::size_t index);
    void openAgentWindow(std::size_t index);
    // Asks whether to start the agent although `reason` kept it from being prepared.
    void offerUnprepared(std::size_t index, const std::string &reason);
    void agentSynchronised(std::size_t index, int exitCode);
    // False, with a message, while a synchronisation is running.
    bool syncIdle();
    // Replaces the finished synchronisation window; null when the tool did not start.
    SyncWindow *startSync(const SyncTool &tool, std::string &error);
    void closeFinishedSyncs();
    AgentWindow *newAgent(const TRect &bounds, const Agent &agent, int number);
    void openBroadcast();
    BroadcastWindow *broadcastWindow() const;
    void sendBroadcast();
    void resetTargets();
    void openResults();
    // Sends saved results to one window to work on them.
    void handOver();
    // Null when no window has the id.
    PromptTarget *findTarget(int id) const;
    std::vector<std::pair<int, std::string>> targets() const;
    void applyAdmin();
    void setLanguageAndReload(const std::string &language);
    void updateStatusLine();
    void minimizeAll();
    void restoreWindows();
    void closeWindows(bool agentsToo);
    std::vector<TWindow *> windows() const;

    ApiClient client_;
    AsyncApiQueue queue_;
    AppStatusLine *statusLine_ = nullptr;
    std::string lastRequest_;
    bool starting_ = true;
    bool admin_ = false; // as /me said
    bool envFile_ = false; // the settings came from --envfile
    int opened_ = 0;
    // Run by idle() once no dialog or menu is open.
    std::function<void()> deferred_;
    bool claudeSignInShown_ = false;
    bool claudeSignIn_ = false; // the instance uses OAuth
    std::vector<std::pair<TWindow *, TRect>> minimized_;
    Broadcaster broadcaster_{[this](int id) { return findTarget(id); }};
};

} // namespace mcpracktui

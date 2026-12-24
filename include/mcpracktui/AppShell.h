#pragma once

#include "mcpracktui/TV.h"
#include "mcpracktui/AgentTools.h"
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/AppStatusLine.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/Comparison.h"

#include <string>
#include <vector>

namespace mcpracktui {

class AgentWindow;
class BroadcastWindow;

class McprackApp : public TApplication {
public:
    explicit McprackApp(const Settings &settings);
    ~McprackApp() override;

    static TMenuBar *initMenuBar(TRect r);
    static TStatusLine *initStatusLine(TRect r);

    void handleEvent(TEvent &event) override;
    void idle() override;
    Boolean valid(ushort command) override;

private:
    void openStatus();
    void openConnection();
    void openEntity(const std::string &id);
    TRect nextWindowBounds();
    void openChat(Conversation conversation);
    void openSavedChats();
    void runSync(std::size_t index);
    void openAgent(std::size_t index);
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
    std::vector<std::pair<TWindow *, TRect>> minimized_;
    Broadcaster broadcaster_{[this](int id) { return findTarget(id); }};
};

} // namespace mcpracktui

#pragma once

#include "mcpracktui/TV.h"
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/AppStatusLine.h"

#include <string>
#include <vector>

namespace mcpracktui {

class McprackApp : public TApplication {
public:
    explicit McprackApp(const Settings &settings);

    static TMenuBar *initMenuBar(TRect r);
    static TStatusLine *initStatusLine(TRect r);

    void handleEvent(TEvent &event) override;
    void idle() override;

private:
    void openStatus();
    void openConnection();
    void openEntity(const std::string &id);
    void applyAdmin();
    void setLanguageAndReload(const std::string &language);
    void updateStatusLine();
    void minimizeAll();
    void restoreWindows();
    void closeWindows();
    std::vector<TWindow *> windows() const;

    ApiClient client_;
    AsyncApiQueue queue_;
    AppStatusLine *statusLine_ = nullptr;
    std::string lastRequest_;
    bool starting_ = true;
    bool admin_ = false; // as /me said
    int opened_ = 0;
    std::vector<std::pair<TWindow *, TRect>> minimized_;
};

} // namespace mcpracktui

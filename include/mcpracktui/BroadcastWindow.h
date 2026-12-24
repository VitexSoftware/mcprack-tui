#pragma once

#include "mcpracktui/CheckList.h"
#include "mcpracktui/ChatInput.h"

#include <string>
#include <utility>
#include <vector>

namespace mcpracktui {

// The prompt shared by the chat and agent windows that are checked. The
// application does the work: cmBroadcastSend, -Reset and -Results.
class BroadcastWindow : public TWindow {
public:
    explicit BroadcastWindow(const TRect &bounds);

    std::string prompt();
    void clearPrompt();
    void focusPrompt();
    void setTargets(std::vector<std::pair<int, std::string>> targets) { targets_->setItems(std::move(targets)); }
    std::vector<int> checkedIds() const { return targets_->checkedIds(); }
    bool sequential() const { return !sequential_->checkedIds().empty(); }
    void setStatus(const std::string &status);

    void draw() override;
    void changeBounds(const TRect &bounds) override;
    void handleEvent(TEvent &event) override;
    void shutDown() override;
    TColorAttr mapColor(uchar index) override;

private:
    void layout();

    ChatInput *input_ = nullptr;
    CheckList *targets_ = nullptr;
    CheckList *sequential_ = nullptr;
    std::vector<TView *> buttons_;
    std::string status_;
    int statusRow_ = -1;
};

} // namespace mcpracktui

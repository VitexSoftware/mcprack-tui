#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/ChatInput.h"
#include "mcpracktui/Pumped.h"
#include "mcpracktui/TranscriptView.h"

#include <memory>
#include <string>
#include <vector>

namespace mcpracktui {

// One conversation with its own request queue, so that several windows can
// answer at once and lists keep loading meanwhile.
class ChatWindow : public TWindow, public Pumped {
public:
    ChatWindow(const TRect &bounds, ApiClient &client, Conversation conversation);

    void pump() override;
    void handleEvent(TEvent &event) override;
    void draw() override;
    void changeBounds(const TRect &bounds) override;
    void shutDown() override;
    TColorAttr mapColor(uchar index) override;

    const std::string &conversationId() const { return conversation_.id; }
    // For a deleted conversation: stops the answer and never saves it again.
    void discard();
    bool discarded() const { return discarded_; }

private:
    struct Model {
        std::string id;
        std::string name;
        int maxInput = 0;
        bool isDefault = false;
    };
    void layout();
    void loadModels();
    void applyModels(const ApiResponse &response);
    void send();
    void finish(const ApiResponse &response);
    void stop();
    void keepAnswer(bool interrupted);
    void save();
    void pickModel();
    void copyAnswer();
    void exportChat();
    void updateTitle();
    void update();

    ApiClient &client_;
    AsyncApiQueue queue_;
    ChatStore store_;
    Conversation conversation_;
    std::vector<Model> models_;
    std::unique_ptr<ChatStream> stream_; // set while an answer is arriving
    TranscriptView *transcript_ = nullptr;
    TScrollBar *scrollBar_ = nullptr;
    ChatInput *input_ = nullptr;
    std::vector<TView *> buttons_;
    std::string error_;
    std::string note_;
    bool discarded_ = false;
    int statusRow_ = -1;
    std::size_t shownBytes_ = 0;
    std::size_t omitted_ = 0;
    int promptTokens_ = -1;
    int completionTokens_ = -1;
    bool shownReasoning_ = false;
};

} // namespace mcpracktui

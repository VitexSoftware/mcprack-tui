#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Caterpillar.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/ChatInput.h"
#include "mcpracktui/PromptTarget.h"
#include "mcpracktui/Pumped.h"
#include "mcpracktui/TranscriptView.h"

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace mcpracktui {

// One conversation with its own request queue, so that several windows can
// answer at once and lists keep loading meanwhile.
class ChatWindow : public TWindow, public Pumped, public PromptTarget {
public:
    ChatWindow(const TRect &bounds, ApiClient &client, Conversation conversation);

    void pump() override;
    void handleEvent(TEvent &event) override;
    void draw() override;
    void changeBounds(const TRect &bounds) override;
    void shutDown() override;
    TColorAttr mapColor(uchar index) override;

    std::string targetLabel() const override;
    std::string modelName() const override { return conversation_.model; }
    bool firstMessage() const override { return conversation_.messages.empty(); }
    std::string unready() const override;
    // Leaves a message being written in the window alone.
    bool sendPrompt(const std::string &text, Done done) override;
    // Saves the code blocks of the last answer as files, into `folder` below
    // artifacts/<instance>, or into one of the conversation.
    void saveAnswerFiles(const std::string &folder = {});
    // Stops and starts a new conversation; the old one stays saved.
    void reset();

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
    // Sends `text`; when it is empty, the unanswered last question again.
    void submit(const std::string &text);
    // Tells the shared prompt how its message ended.
    void report(const std::string &error);
    void finish(const ApiResponse &response);
    void stop();
    void keepAnswer(bool interrupted, const std::string &error);
    void save();
    void pickModel();
    void copyAnswer();
    void exportChat();
    void updateTitle();
    void update();
    // The model, the state of the answer and the caterpillar.
    std::string statusText() const;
    int caterpillarColumn() const;
    int caterpillarWidth() const;
    void drawStatus();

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
    Done done_; // set while the answer to a shared prompt is awaited
    RunOutcome outcome_;
    std::chrono::steady_clock::time_point sentAt_;
    int statusRow_ = -1;
    Caterpillar caterpillar_;
    std::string shownCaterpillar_;
    std::size_t shownBytes_ = 0;
    std::size_t omitted_ = 0;
    int promptTokens_ = -1;
    int completionTokens_ = -1;
    bool shownReasoning_ = false;
};

} // namespace mcpracktui

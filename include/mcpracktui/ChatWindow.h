#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/ApprovalPanel.h"
#include "mcpracktui/Caterpillar.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/ChatInput.h"
#include "mcpracktui/PromptTarget.h"
#include "mcpracktui/Pumped.h"
#include "mcpracktui/TranscriptView.h"

#include <chrono>
#include <memory>
#include <set>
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
    // A question to a group: the model may ask for tools, several times over.
    struct Turn {
        nlohmann::json calls = nlohmann::json::array(); // of the last step
        nlohmann::json meta = nlohmann::json::object(); // about the tools, by name
        std::size_t next = 0;                           // the call to decide or run
        int steps = 0;
        bool asking = false;  // waits for the user's permission
        bool running = false; // the tool of calls[next]
        int promptTokens = -1;
        int completionTokens = -1;
    };
    bool busy() const { return stream_ || turn_; }
    void pickGroup();
    void requestStep();
    void takeStep(const ApiResponse &response);
    void nextCall();
    void runCall();
    void decide(unsigned short command);
    void addResult(const std::string &content);
    void endTurn(const std::string &error);
    void stopTurn(const std::string &reason);
    std::string callLabel(const nlohmann::json &call) const;
    std::string toolTitle(const nlohmann::json &call) const;
    void layout();
    int modelMaxInput() const; // of the model in use; 0 = not told
    int contextWidth() const;  // cells of the status row the context takes
    void updateContext();
    void measureContext(int promptTokens, int completionTokens);
    // The input, or the Deny button while a tool waits for permission.
    void focusDefault();
    // Rings the terminal bell.
    static void beep();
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
    ApprovalPanel *panel_ = nullptr; // instead of the input while asking
    std::vector<TView *> buttons_;
    std::vector<TView *> approvalButtons_; // Allow, Always, Deny, Stop
    std::unique_ptr<Turn> turn_;           // set while a group chat works
    std::set<std::string> allowed_;        // tools not asked about in this window
    nlohmann::json toolServers_;           // the server's choice of servers, passed back
    std::string error_;
    std::string note_;
    bool discarded_ = false;
    Done done_; // set while the answer to a shared prompt is awaited
    RunOutcome outcome_;
    std::chrono::steady_clock::time_point sentAt_;
    int statusRow_ = -1;
    tvw::ProgressBar *context_ = nullptr;
    int contextTokens_ = -1;        // as the server counted them; -1 = not told
    std::size_t measured_ = 0;      // messages which contextTokens_ covers
    bool contextEstimated_ = false; // part of the shown value is a guess
    bool viewable_ = false; // the waiting call can be read in full
    std::chrono::steady_clock::time_point askedAt_{}; // when the last question appeared
    bool shownAsking_ = false; // the title marks a waiting window
    Caterpillar caterpillar_;
    std::string shownCaterpillar_;
    std::size_t shownBytes_ = 0;
    std::size_t omitted_ = 0;
    int promptTokens_ = -1;
    int completionTokens_ = -1;
    long waitMs_ = -1; // of the last answer
    long firstTextMs_ = -1; // of the answer being received
    long elapsedMs() const; // since the request was sent
    bool shownReasoning_ = false;
};

} // namespace mcpracktui

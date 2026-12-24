#pragma once

#include <functional>
#include <string>

namespace mcpracktui {

// What a chat measured about one answer.
struct RunOutcome {
    std::string model;
    std::string answer;
    std::string finishReason;
    std::string error; // empty = the answer is complete
    long firstTextMs = -1;
    long totalMs = -1;
    int promptTokens = -1;
    int completionTokens = -1;
};

// A window the shared prompt can be sent to.
class PromptTarget {
public:
    using Done = std::function<void(const RunOutcome &)>;

    PromptTarget();
    virtual ~PromptTarget() = default;

    // Stays with the window's place, also across a reset.
    int targetId() const { return id_; }
    void setTargetId(int id) { id_ = id; }
    // Unique for one process or conversation window.
    const std::string &targetSerial() const { return serial_; }

    virtual std::string targetLabel() const = 0;
    virtual std::string agentName() const { return {}; } // empty for a chat
    virtual std::string modelName() const { return {}; }
    virtual bool firstMessage() const { return false; }
    // Why it cannot take a prompt now; empty when it can.
    virtual std::string unready() const = 0;
    // `done` is called once, only by targets that can tell when they finish.
    virtual bool sendPrompt(const std::string &text, Done done) = 0;
    virtual std::string screenText() { return {}; }

private:
    int id_;
    std::string serial_;
};

} // namespace mcpracktui

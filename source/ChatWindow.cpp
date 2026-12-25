#include "mcpracktui/ChatWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Results.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/i18n.h"

#include <ctime>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mcpracktui {

namespace {

// Like the web chat: a model which keeps asking for tools has to stop.
constexpr int kMaxSteps = 15;
// A model may need minutes to load, and a tool may be slow.
constexpr long kToolTimeoutMs = 600000;
// Allow is ignored this long after a question appears.
constexpr std::chrono::milliseconds kAnswerDelay{400};
// The bar of the context occupancy, and the narrowest window which has one.
constexpr int kContextBar = 16;
constexpr int kContextMinWidth = 56;
// How much of a tool result the transcript shows; the model gets all of it.
constexpr std::size_t kShownResult = 1500;

// " (22:41:19, 12.3 s)": when a message was sent or arrived, and how long it took.
std::string messageDetails(const ChatMessage &m) {
    std::string details;
    const auto add = [&details](const std::string &part) { details += (details.empty() ? "" : ", ") + part; };
    if (m.time > 0) {
        add(formatClock(m.time));
    }
    if (m.interrupted) {
        add(_("interrupted"));
    }
    if (m.waitMs >= 0) {
        add(formatSeconds(m.waitMs));
    }
    if (m.firstTextMs >= 0) {
        add(std::string(_("first text")) + " " + formatSeconds(m.firstTextMs));
    }
    return details.empty() ? details : " (" + details + ")";
}

std::string apiError(const ApiResponse &response) {
    if (response.status == 403 && response.code == "insufficient_scope") {
        return _("This API token cannot chat with MCP tools: it needs the chat:access and llm:access scopes.");
    }
    return response.error;
}

std::string shortened(const std::string &text) {
    if (text.size() <= kShownResult) {
        return text;
    }
    std::size_t cut = kShownResult;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
        --cut;
    }
    return text.substr(0, cut) + "...";
}

// Positions in approvalButtons_.
constexpr std::size_t kAlways = 1;
constexpr std::size_t kDeny = 2;

// The font of the Linux console lacks some of the block characters.
bool plainConsole() {
    const char *term = std::getenv("TERM");
    return term != nullptr && std::strcmp(term, "linux") == 0;
}

} // namespace

ChatWindow::ChatWindow(const TRect &bounds, ApiClient &client, Conversation conversation)
    : TWindowInit(&TWindow::initFrame),
      TWindow(bounds, "", wnNoNumber),
      client_(client),
      store_(client.settings().url),
      conversation_(std::move(conversation)),
      caterpillar_(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()),
                   plainConsole()) {
    options |= ofTileable;
    // Children are placed by layout(): grow modes do not survive a window
    // minimized to two rows.
    scrollBar_ = new TScrollBar(TRect(0, 0, 1, 3));
    insert(scrollBar_);
    transcript_ = new TranscriptView(TRect(0, 0, 10, 3), scrollBar_);
    insert(transcript_);
    input_ = new ChatInput(TRect(0, 0, 10, 3));
    insert(input_);
    panel_ = new ApprovalPanel(TRect(0, 0, 10, 3));
    panel_->setState(sfVisible, False);
    insert(panel_);
    context_ = new tvw::ProgressBar(TRect(0, 0, kContextBar, 1));
    context_->setState(sfVisible, False);
    insert(context_);
    const std::pair<const char *, ushort> buttons[] = {{_("Send"), cmChatSend},
                                                       {_("Stop"), cmChatStop},
                                                       {_("Model"), cmChatModel},
                                                       {_("Group"), cmChatGroup},
                                                       {_("Copy"), cmChatCopy},
                                                       {_("Save"), cmChatSave}};
    for (const auto &b : buttons) {
        TView *button = new AppButton(TRect(0, 0, 11, 2), b.first, b.second, bfNormal);
        insert(button);
        buttons_.push_back(button);
    }
    // Shown instead of the others while a tool waits for permission. They have
    // no hot keys: a letter typed elsewhere must not run a tool.
    const std::pair<const char *, ushort> approval[] = {{_("Allow"), cmChatAllow},
                                                        {_("Always"), cmChatAllowAlways},
                                                        {_("Deny"), cmChatDeny},
                                                        {_("Stop"), cmChatStop}};
    for (const auto &b : approval) {
        TView *button = new AppButton(TRect(0, 0, 11, 2), b.first, b.second, bfNormal);
        insert(button);
        approvalButtons_.push_back(button);
    }
    layout();
    updateTitle();
    input_->select();
    loadModels();
    update();
}

// Short windows (tiled, minimized) lose the buttons first, then input rows. A
// question about a tool keeps its buttons as long as there is room for them.
void ChatWindow::layout() {
    const int w = size.x;
    const int h = size.y;
    const bool asking = turn_ && turn_->asking;
    const bool body = h >= 6;
    const bool buttons = asking ? body : h >= 12;
    const int buttonsTop = buttons ? h - 3 : h - 1;
    int inputTop = buttonsTop - (h >= 9 ? 3 : 1);
    bool transcript = body;
    if (asking) {
        // The panel takes the place of the input and some of the transcript,
        // all of it when what would be left is of no use.
        inputTop = std::max(1, buttonsTop - 6);
        if (inputTop < 4) {
            inputTop = 1;
            transcript = false;
        }
    }
    statusRow_ = transcript ? inputTop - 1 : -1;
    // Placing a view may move the focus, so remember where it was first.
    TView *const focused = current;
    const auto place = [](TView *view, bool visible, TRect r) {
        if (visible) {
            view->changeBounds(r);
            view->setState(sfVisible, True);
        } else {
            view->setState(sfVisible, False);
        }
    };
    place(scrollBar_, transcript, TRect(w - 1, 1, w, statusRow_));
    place(transcript_, transcript, TRect(1, 1, w - 1, statusRow_));
    place(input_, body && !asking, TRect(1, inputTop, w - 1, buttonsTop));
    place(panel_, body && asking, TRect(1, inputTop, w - 1, buttonsTop));
    // Always is not offered for a destructive or unknown tool.
    bool destructive = false;
    bool always = false;
    if (asking) {
        const auto function = jsonAt(turn_->calls[turn_->next], "function");
        const std::string name = jsonToString(jsonAt(function, "name"));
        const auto meta = toolInfo(turn_->meta, name);
        const std::string server = jsonToString(jsonAt(meta, "server"));
        const std::string tool = jsonToString(jsonAt(meta, "tool_name"));
        destructive = jsonToBool(meta, "destructive");
        always = !toolGrantKey(meta, name).empty();
        panel_->set(showHidden(sanitize(server.empty() || tool.empty() ? name : server + ": " + tool)),
                    showHidden(sanitize(jsonToString(jsonAt(function, "arguments")))), destructive, transcript);
    }
    // Nothing is allowed unseen: a minimized window shows nothing, and a low
    // one may have cut the arguments with no transcript to read them in.
    viewable_ = asking && body && (transcript || panel_->showsAll());
    const auto row = [&](const std::vector<TView *> &views, bool visible) {
        const auto offered = [&](TView *view) {
            if (view == approvalButtons_[kAlways]) {
                return always && viewable_;
            }
            return view != approvalButtons_[0] || viewable_;
        };
        // Every button keeps its place: a click meant for Deny of the previous
        // question must not land on Always of the next one.
        const auto count = views.size();
        const int width = std::max(4, std::min(11, (w - 2) / static_cast<int>(count)));
        int x = 1;
        for (TView *view : views) {
            if (!offered(view)) {
                view->setState(sfVisible, False);
                x += width;
                continue;
            }
            place(view, visible, TRect(x, buttonsTop, x + width, h - 1));
            x += width;
        }
    };
    row(buttons_, buttons && !asking);
    row(approvalButtons_, buttons && asking);
    // Showing a button would move the focus to it, and Enter or Space meant
    // for the message must not press it.
    if (focused != nullptr && (focused->state & sfVisible) != 0) {
        focused->select();
    } else if (body) {
        focusDefault();
    }
    updateContext();
    if (asking != shownAsking_) {
        shownAsking_ = asking;
        updateTitle();
        if (asking) {
            beep();
        }
    }
}

// A button is pressed by Space only, so an Enter typed into the input cannot
// answer a question which has just appeared.
int ChatWindow::modelMaxInput() const {
    for (const auto &m : models_) {
        if (conversation_.model.empty() ? m.isDefault : m.id == conversation_.model) {
            return m.maxInput;
        }
    }
    return 0;
}

int ChatWindow::contextWidth() const {
    // The label, "~" of an estimate, blanks around and the bar.
    return context_ != nullptr && (context_->state & sfVisible) != 0 ? strwidth(_("context")) + 4 + kContextBar : 0;
}

// The server tells the size of a request with its answer: the messages up to
// this one. Without it, and for what came later, the size is estimated.
void ChatWindow::measureContext(int promptTokens, int completionTokens) {
    if (promptTokens < 0) {
        return;
    }
    contextTokens_ = promptTokens + std::max(completionTokens, 0);
    measured_ = conversation_.messages.size();
}

void ChatWindow::updateContext() {
    if (context_ == nullptr) {
        return;
    }
    const int maximum = modelMaxInput();
    // A waiting question needs the whole status row.
    const bool visible = maximum > 0 && statusRow_ >= 0 && size.x >= kContextMinWidth && !(turn_ && turn_->asking);
    if (!visible) {
        context_->setState(sfVisible, False);
        return;
    }
    TRect r(size.x - 2 - kContextBar, statusRow_, size.x - 2, statusRow_ + 1);
    context_->changeBounds(r);
    context_->setState(sfVisible, True);

    const bool tools = conversation_.group.active();
    const bool measured = contextTokens_ >= 0 && measured_ <= conversation_.messages.size();
    const std::size_t from = measured ? measured_ : 0;
    std::size_t used = (measured ? static_cast<std::size_t>(contextTokens_) : 0) +
                       estimateTokens(conversation_.messages, from, tools);
    const std::size_t streamed = stream_ ? stream_->content().size() / 3 : 0;
    used += streamed;
    contextEstimated_ = !measured || from < conversation_.messages.size() || streamed > 0;
    context_->setRange(maximum);
    context_->setValue(static_cast<long>(used));
}

void ChatWindow::focusDefault() {
    if (turn_ && turn_->asking) {
        approvalButtons_[kDeny]->select();
    } else {
        input_->select();
    }
}

void ChatWindow::beep() {
    if (std::FILE *tty = std::fopen("/dev/tty", "w")) {
        std::fputc('\a', tty);
        std::fclose(tty);
    }
}

void ChatWindow::changeBounds(const TRect &bounds) {
    TWindow::changeBounds(bounds); // reallocates the group's buffer
    layout();
    redraw(); // else the buffer keeps what the children left behind
    drawView();
}

void ChatWindow::loadModels() {
    queue_.enqueue(client_, {"GET", "/me/llm/models", nullptr, false},
                   [this](const ApiResponse &response) { applyModels(response); });
}

void ChatWindow::applyModels(const ApiResponse &response) {
    if (!response.ok || !response.data.is_array()) {
        error_ = response.ok ? std::string(_("The server returned an unexpected answer.")) : response.error;
        update();
        return;
    }
    models_.clear();
    for (const auto &item : response.data) {
        Model m;
        m.id = jsonToString(jsonAt(item, "id"));
        m.name = jsonToString(jsonAt(item, "name"));
        m.maxInput = jsonToInt(item, "max_input_tokens");
        if (m.maxInput <= 0) {
            m.maxInput = jsonToInt(item, "context_window");
        }
        m.isDefault = jsonToBool(item, "default");
        if (!m.id.empty()) {
            models_.push_back(std::move(m));
        }
    }
    const auto chosen = std::find_if(models_.begin(), models_.end(),
                                     [this](const Model &m) { return m.id == conversation_.model; });
    // While an answer arrives, the request has already named its model.
    if (chosen == models_.end() && !stream_) {
        if (!conversation_.model.empty()) {
            note_ = std::string(_("The model is no longer available:")) + " " + conversation_.model;
        }
        const auto d = std::find_if(models_.begin(), models_.end(), [](const Model &m) { return m.isDefault; });
        conversation_.model = d != models_.end() ? d->id : "";
    }
    // A chat with a group can use the server's default model without any.
    if (models_.empty() && !conversation_.group.active()) {
        error_ = _("No model is available to you.");
    }
    update();
}

void ChatWindow::send() {
    if (busy()) {
        return;
    }
    const std::string text = trim(input_->text());
    const auto &messages = conversation_.messages;
    // Enter on an empty line asks an unanswered question again.
    if (text.empty() && (messages.empty() || messages.back().role == "assistant")) {
        return;
    }
    if (!text.empty()) {
        input_->clear();
    }
    submit(text);
}

std::string ChatWindow::targetLabel() const {
    std::string label = std::string("Chat: ") +
                        (conversation_.title.empty() ? std::string(_("New chat")) : sanitize(conversation_.title));
    if (!conversation_.model.empty()) {
        label = "Chat [" + sanitize(conversation_.model) + "]" + label.substr(4);
    }
    return label;
}

std::string ChatWindow::unready() const {
    if (discarded_) {
        return _("deleted");
    }
    return busy() ? _("answering") : "";
}

bool ChatWindow::sendPrompt(const std::string &text, Done done) {
    if (!unready().empty() || text.empty()) {
        return false;
    }
    done_ = std::move(done);
    outcome_ = {};
    outcome_.model = conversation_.model;
    submit(text);
    return true;
}

void ChatWindow::reset() {
    stop();
    Conversation fresh;
    fresh.model = conversation_.model;
    fresh.group = conversation_.group;
    conversation_ = std::move(fresh);
    allowed_.clear();
    toolServers_ = nullptr;
    input_->clear();
    caterpillar_.stop();
    error_.clear();
    note_.clear();
    omitted_ = 0;
    promptTokens_ = completionTokens_ = -1;
    waitMs_ = -1;
    contextTokens_ = -1;
    measured_ = 0;
    updateTitle();
    update();
}

long ChatWindow::elapsedMs() const {
    return static_cast<long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sentAt_).count());
}

void ChatWindow::report(const std::string &error) {
    if (!done_) {
        return;
    }
    outcome_.error = error;
    outcome_.totalMs = elapsedMs();
    if (stream_) {
        outcome_.answer = stream_->content();
        outcome_.finishReason = stream_->finishReason();
        outcome_.promptTokens = stream_->promptTokens();
        outcome_.completionTokens = stream_->completionTokens();
    }
    const Done done = std::move(done_);
    done_ = nullptr;
    done(outcome_);
}

void ChatWindow::submit(const std::string &text) {
    auto &messages = conversation_.messages;
    if (!text.empty()) {
        if (conversation_.title.empty()) {
            conversation_.title = chatTitle(text);
            updateTitle();
        }
        messages.push_back({"user", text, false});
        messages.back().time = std::time(nullptr);
    }
    error_.clear();
    note_.clear();
    promptTokens_ = completionTokens_ = -1;
    waitMs_ = -1;
    firstTextMs_ = -1;
    save();

    if (conversation_.group.active()) {
        sentAt_ = std::chrono::steady_clock::now();
        turn_ = std::make_unique<Turn>();
        requestStep();
        return;
    }
    int maxInput = 0;
    for (const auto &m : models_) {
        if (m.id == conversation_.model) {
            maxInput = m.maxInput;
        }
    }
    ChatContext context = requestMessages(messages, maxInput);
    omitted_ = context.omitted;
    nlohmann::json body = {{"messages", std::move(context.messages)},
                           {"stream", true},
                           {"stream_options", {{"include_usage", true}}}};
    if (!conversation_.model.empty()) {
        body["model"] = conversation_.model; // else the user's default
    }
    sentAt_ = std::chrono::steady_clock::now();
    stream_ = std::make_unique<ChatStream>();
    shownBytes_ = 0;
    shownReasoning_ = false;
    ApiRequest request{"POST", "/chat/completions", std::move(body), false};
    request.llm = true;
    ChatStream *stream = stream_.get();
    request.onData = [stream](const std::string &piece) { stream->feed(piece); };
    queue_.enqueue(client_, std::move(request), [this](const ApiResponse &response) { finish(response); });
    caterpillar_.start(std::chrono::steady_clock::now());
    update();
}

// One request to the model, with the tools of the group.
void ChatWindow::requestStep() {
    if (turn_->steps >= kMaxSteps) {
        note_ = _("The model asked for tools too many times; the answer was stopped.");
        endTurn({});
        return;
    }
    ++turn_->steps;
    int maxInput = 0;
    for (const auto &m : models_) {
        if (m.id == conversation_.model) {
            maxInput = m.maxInput;
        }
    }
    ChatContext context = requestMessages(conversation_.messages, maxInput, true);
    omitted_ = context.omitted;
    nlohmann::json body = {{"group", conversation_.group.id}, {"messages", std::move(context.messages)}};
    if (!conversation_.model.empty()) {
        body["model"] = conversation_.model;
    }
    if (!toolServers_.is_null()) {
        body["tool_servers"] = toolServers_;
    }
    ApiRequest request{"POST", "/chat/complete", std::move(body), false};
    request.timeoutMs = kToolTimeoutMs;
    queue_.enqueue(client_, std::move(request), [this](const ApiResponse &response) { takeStep(response); });
    caterpillar_.start(std::chrono::steady_clock::now());
    update();
}

void ChatWindow::takeStep(const ApiResponse &response) {
    if (!turn_) {
        return;
    }
    const auto message = jsonAt(response.data, "message");
    if (!response.ok || !message.is_object()) {
        error_ = response.ok ? std::string(_("The server returned an unexpected answer.")) : apiError(response);
        endTurn(error_);
        return;
    }
    const std::string content = jsonToString(jsonAt(message, "content"));
    nlohmann::json calls = jsonAt(message, "tool_calls");
    if (!calls.is_array()) {
        calls = nlohmann::json::array();
    }
    const auto usage = jsonAt(response.data, "usage");
    const auto add = [&usage](int &total, const char *key) {
        const int n = jsonToInt(usage, key, -1);
        if (n >= 0) {
            total = std::max(total, 0) + n;
        }
    };
    add(turn_->promptTokens, "prompt_tokens");
    add(turn_->completionTokens, "completion_tokens");
    // The turn sums all its steps; the context is what the last one took.
    const int stepPrompt = jsonToInt(usage, "prompt_tokens", -1);
    const int stepCompletion = jsonToInt(usage, "completion_tokens", -1);
    const std::string note = jsonToString(jsonAt(response.data, "note"));
    if (!note.empty()) {
        note_ = sanitize(note);
    }
    const auto servers = jsonAt(response.data, "tool_servers");
    if (!servers.is_null()) {
        toolServers_ = servers;
    }
    const auto tools = jsonAt(response.data, "tools");
    if (tools.is_object()) {
        turn_->meta.update(tools);
    }
    if (firstTextMs_ < 0 && !content.empty()) {
        firstTextMs_ = elapsedMs();
    }
    if (done_ && outcome_.firstTextMs < 0 && !content.empty()) {
        outcome_.firstTextMs = elapsedMs();
    }
    if (!content.empty() || !calls.empty()) {
        ChatMessage answer{"assistant", content, false};
        answer.time = std::time(nullptr);
        if (calls.empty()) {
            answer.waitMs = elapsedMs();
            answer.firstTextMs = firstTextMs_;
        }
        answer.toolCalls = calls.empty() ? nlohmann::json() : calls;
        conversation_.messages.push_back(std::move(answer));
        measureContext(stepPrompt, stepCompletion);
    }
    if (calls.empty()) {
        outcome_.answer = content;
        outcome_.finishReason = "stop";
        if (content.empty()) {
            note_ = _("The model sent an empty answer.");
        } else if (note_.empty() && !extractArtifacts(content).empty()) {
            note_ = _("The answer contains files: LLM, Save files from the answer.");
        }
        endTurn({});
        return;
    }
    turn_->calls = std::move(calls);
    turn_->next = 0;
    save();
    nextCall();
}

// Server, tool and whether it is destructive; this cannot be pushed aside by
// the arguments.
std::string ChatWindow::toolTitle(const nlohmann::json &call) const {
    const std::string name = jsonToString(jsonAt(jsonAt(call, "function"), "name"));
    const auto meta = turn_ ? toolInfo(turn_->meta, name) : nlohmann::json();
    const std::string server = jsonToString(jsonAt(meta, "server"));
    const std::string tool = jsonToString(jsonAt(meta, "tool_name"));
    std::string title = server.empty() || tool.empty() ? name : server + ": " + tool;
    if (jsonToBool(meta, "destructive")) {
        title = std::string("[") + _("destructive") + "] " + title; // first: the end may be cut off
    }
    return showHidden(sanitize(title));
}

std::string ChatWindow::callLabel(const nlohmann::json &call) const {
    const std::string arguments = jsonToString(jsonAt(jsonAt(call, "function"), "arguments"));
    return toolTitle(call) + " " + showHidden(sanitize(arguments));
}

// Runs the next call, asks about it, or goes back to the model.
void ChatWindow::nextCall() {
    if (turn_->next >= turn_->calls.size()) {
        requestStep();
        return;
    }
    const std::string name = jsonToString(jsonAt(jsonAt(turn_->calls[turn_->next], "function"), "name"));
    const auto meta = toolInfo(turn_->meta, name);
    // Checked for every call: a granted tool may have become destructive.
    // "Always run" may have been granted in the web chat.
    const std::string key = toolGrantKey(meta, name);
    if (!key.empty() && (allowed_.count(key) != 0 || jsonToBool(meta, "always_approved"))) {
        runCall();
        return;
    }
    turn_->asking = true;
    askedAt_ = std::chrono::steady_clock::now();
    caterpillar_.stop();
    layout();
    update();
}

void ChatWindow::runCall() {
    const auto function = jsonAt(turn_->calls[turn_->next], "function");
    nlohmann::json body = {{"group", conversation_.group.id},
                           {"name", jsonToString(jsonAt(function, "name"))},
                           {"arguments", jsonAt(function, "arguments")}};
    if (body["arguments"].is_null()) {
        body["arguments"] = "{}";
    }
    ApiRequest request{"POST", "/chat/tool", std::move(body), false};
    request.timeoutMs = kToolTimeoutMs;
    turn_->asking = false;
    turn_->running = true;
    queue_.enqueue(client_, std::move(request), [this](const ApiResponse &response) {
        if (!turn_) {
            return;
        }
        // The model is told about a failure, so that it can react.
        addResult(response.ok ? jsonToString(jsonAt(response.data, "content"))
                              : "Tool call failed: " + apiError(response));
        nextCall();
    });
    caterpillar_.start(std::chrono::steady_clock::now());
    layout();
    update();
}

// Stores the result of the current call and moves on to the next one.
void ChatWindow::addResult(const std::string &content) {
    const auto &call = turn_->calls[turn_->next];
    ChatMessage result{"tool", content, false};
    result.callId = jsonToString(jsonAt(call, "id"));
    result.toolName = callLabel(call);
    conversation_.messages.push_back(std::move(result));
    ++turn_->next;
    turn_->running = false;
    save();
}

void ChatWindow::decide(unsigned short command) {
    if (!turn_ || !turn_->asking || (command != cmChatDeny && !viewable_)) {
        return;
    }
    // A double click or a repeated key must not answer the next question too.
    if (command != cmChatDeny && std::chrono::steady_clock::now() - askedAt_ < kAnswerDelay) {
        return;
    }
    if (command == cmChatDeny) {
        turn_->asking = false;
        addResult("The user denied this tool call.");
        layout();
        nextCall();
        update();
        return;
    }
    if (command == cmChatAllowAlways) {
        const std::string name = jsonToString(jsonAt(jsonAt(turn_->calls[turn_->next], "function"), "name"));
        const std::string key = toolGrantKey(toolInfo(turn_->meta, name), name);
        // A destructive or unknown tool is approved call by call.
        if (key.empty()) {
            note_ = _("A destructive tool has to be allowed call by call.");
            update();
            return;
        }
        allowed_.insert(key);
    }
    runCall();
}

void ChatWindow::endTurn(const std::string &error) {
    // Before save(), which may change what `error` refers to.
    if (error.empty()) {
        caterpillar_.complete(std::chrono::steady_clock::now());
    } else {
        caterpillar_.stop();
    }
    waitMs_ = elapsedMs();
    promptTokens_ = turn_->promptTokens;
    completionTokens_ = turn_->completionTokens;
    outcome_.promptTokens = promptTokens_;
    outcome_.completionTokens = completionTokens_;
    report(error);
    turn_.reset();
    save();
    layout();
    update();
}

// Gives every call which is left a result, so that the chat can go on.
void ChatWindow::stopTurn(const std::string &reason) {
    queue_.cancel();
    if (turn_->running) {
        addResult("Stopped by the user while running; the tool may have completed anyway.");
    }
    while (turn_->next < turn_->calls.size()) {
        addResult("The user stopped before this tool ran.");
    }
    turn_->asking = false;
    endTurn(reason);
}

void ChatWindow::pickGroup() {
    if (busy()) {
        return;
    }
    const ApiResponse response = client_.fetchAll("/groups");
    if (!response.ok) {
        error_ = apiError(response);
        update();
        return;
    }
    std::vector<ChatGroup> groups{ChatGroup{}};
    std::vector<std::string> labels{_("(none - chat without tools)")};
    std::vector<std::string> leftOut{std::string()};
    int current = conversation_.group.active() ? -1 : 0;
    for (const auto &item : response.data) {
        ChatGroup group;
        group.id = jsonToString(jsonAt(item, "id"));
        group.name = jsonToString(jsonAt(item, "name"));
        const auto names = jsonAt(item, "server_names");
        std::string list;
        if (names.is_array()) {
            for (const auto &name : names) {
                group.serverNames.push_back(jsonToString(name));
                list += (list.empty() ? "" : ", ") + group.serverNames.back();
            }
        }
        group.unavailable = jsonToInt(item, "unavailable");
        if (!group.active()) {
            continue;
        }
        if (group.id == conversation_.group.id) {
            current = static_cast<int>(groups.size());
        }
        std::string inactive;
        for (const auto &name : jsonAt(item, "inactive_server_names")) {
            inactive += (inactive.empty() ? "" : ", ") + jsonToString(name);
        }
        leftOut.push_back(sanitize(inactive));
        labels.push_back(sanitize(group.name + " - " + list));
        groups.push_back(std::move(group));
    }
    if (groups.size() == 1) {
        note_ = _("You have no group of MCP servers. Create one on the Groups page of the web interface.");
        update();
        return;
    }
    const int at = pickIndex(labels, _("MCP server group"), current);
    if (at < 0 || busy()) {
        return;
    }
    conversation_.group = groups[static_cast<std::size_t>(at)];
    allowed_.clear();
    toolServers_ = nullptr;
    error_.clear();
    note_.clear();
    if (conversation_.group.unavailable > 0) {
        note_ = std::string(_("Servers of the group which you cannot use:")) + " " +
                std::to_string(conversation_.group.unavailable);
    }
    const std::string &inactive = leftOut[static_cast<std::size_t>(at)];
    if (!inactive.empty()) {
        note_ += (note_.empty() ? "" : "\n") + std::string(_("The chat leaves out these servers of the group:")) + " " +
                 inactive;
    }
    save();
    update();
}

void ChatWindow::pump() {
    // First: it bounces on when nothing is being loaded any more.
    if ((caterpillar_.active() || !shownCaterpillar_.empty()) &&
        caterpillar_.frame(std::chrono::steady_clock::now(), caterpillarWidth()) != shownCaterpillar_) {
        drawStatus();
    }
    if (!queue_.busy()) {
        return;
    }
    queue_.pump(false); // several windows must not add up their waits
    if (stream_ && firstTextMs_ < 0 && !stream_->content().empty()) {
        firstTextMs_ = elapsedMs();
    }
    if (stream_ && done_ && outcome_.firstTextMs < 0 && !stream_->content().empty()) {
        outcome_.firstTextMs = elapsedMs();
    }
    if (stream_ && (stream_->content().size() != shownBytes_ || stream_->reasoning() != shownReasoning_)) {
        shownBytes_ = stream_->content().size();
        shownReasoning_ = stream_->reasoning();
        update();
    }
}

// Moves what has arrived into the conversation.
void ChatWindow::keepAnswer(bool interrupted, const std::string &error) {
    // Before save(), which may change what `error` refers to.
    if (error.empty()) {
        caterpillar_.complete(std::chrono::steady_clock::now());
    } else {
        caterpillar_.stop();
    }
    waitMs_ = elapsedMs();
    report(error);
    if (!stream_->content().empty()) {
        conversation_.messages.push_back({"assistant", stream_->content(), interrupted, waitMs_});
        ChatMessage &answer = conversation_.messages.back();
        answer.time = std::time(nullptr);
        // All of it may have arrived at once, before idle() saw any.
        answer.firstTextMs = firstTextMs_ >= 0 ? firstTextMs_ : waitMs_;
    }
    promptTokens_ = stream_->promptTokens();
    completionTokens_ = stream_->completionTokens();
    measureContext(promptTokens_, completionTokens_);
    stream_.reset();
    save();
}

void ChatWindow::finish(const ApiResponse &response) {
    if (!stream_) {
        return;
    }
    bool interrupted = true;
    if (!response.ok) {
        error_ = response.error;
    } else if (!stream_->error().empty()) {
        error_ = stream_->error();
    } else if (!stream_->finished()) {
        error_ = _("The answer was cut off.");
    } else {
        interrupted = stream_->finishReason() == "length";
        if (interrupted) {
            note_ = _("The model reached its output limit.");
        } else if (stream_->content().empty()) {
            note_ = _("The model sent an empty answer.");
        }
    }
    if (note_.empty() && error_.empty() && !extractArtifacts(stream_->content()).empty()) {
        note_ = _("The answer contains files: LLM, Save files from the answer.");
    }
    keepAnswer(interrupted, error_);
    update();
}

void ChatWindow::stop() {
    if (turn_) {
        stopTurn(_("Stopped."));
        note_ = _("Stopped.");
        if (models_.empty()) {
            loadModels(); // it was still waiting in the cancelled queue
        }
        update();
        return;
    }
    if (!stream_) {
        return;
    }
    queue_.cancel();
    keepAnswer(true, _("Stopped."));
    note_ = _("Stopped.");
    if (models_.empty()) {
        loadModels(); // it was still waiting in the cancelled queue
    }
    update();
}

void ChatWindow::shutDown() {
    queue_.cancel();
    if (stream_) {
        keepAnswer(true, _("window closed"));
    } else if (turn_) {
        stopTurn(_("window closed"));
    }
    transcript_ = nullptr;
    scrollBar_ = nullptr;
    input_ = nullptr;
    panel_ = nullptr;
    context_ = nullptr;
    buttons_.clear();
    approvalButtons_.clear();
    TWindow::shutDown();
}

void ChatWindow::discard() {
    discarded_ = true;
    caterpillar_.stop();
    queue_.cancel();
    report(_("conversation deleted"));
    turn_.reset();
    layout(); // takes the question about a tool away
    stream_.reset(); // stays visible: hidden, it would keep the focus when destroyed
}

void ChatWindow::save() {
    if (discarded_ || conversation_.messages.empty()) {
        return;
    }
    const std::string error = store_.save(conversation_);
    if (!error.empty()) {
        error_ = std::string(_("The conversation could not be saved:")) + " " + error;
    }
}

void ChatWindow::updateTitle() {
    delete[] title;
    const std::string text = conversation_.title.empty() ? std::string(_("New chat")) : sanitize(conversation_.title);
    title = newStr(turn_ && turn_->asking ? "(?) " + text : text);
    if (frame != nullptr) {
        frame->drawView();
    }
}

// Rebuilds the transcript and the status row.
void ChatWindow::update() {
    std::vector<TranscriptBlock> blocks;
    const auto add = [&blocks](const ChatMessage &m) {
        const bool user = m.role == "user";
        const std::string name = std::string(user ? _("You") : _("Assistant")) + messageDetails(m);
        blocks.push_back({user ? TranscriptBlock::UserName : TranscriptBlock::AssistantName, name + ":"});
        blocks.push_back({user ? TranscriptBlock::User : TranscriptBlock::Assistant, m.content});
    };
    for (const auto &m : conversation_.messages) {
        if (m.role == "tool") {
            blocks.push_back({TranscriptBlock::AssistantName, std::string(_("Tool")) + " " + m.toolName});
            blocks.push_back({TranscriptBlock::Note, shortened(m.content)});
        } else if (!m.content.empty()) {
            add(m);
        }
    }
    if (turn_ && turn_->next < turn_->calls.size()) {
        const std::string label = callLabel(turn_->calls[turn_->next]);
        blocks.push_back({TranscriptBlock::AssistantName,
                          std::string(turn_->asking ? _("Allow this tool call?") : _("Running the tool")) + " " +
                              label});
        if (turn_->asking) {
            // Named again below the arguments, where the view stops.
            blocks.push_back({TranscriptBlock::AssistantName, toolTitle(turn_->calls[turn_->next])});
        }
    }
    if (stream_ && !stream_->content().empty()) {
        add({"assistant", stream_->content()});
    }
    if (blocks.empty()) {
        blocks.push_back({TranscriptBlock::Note,
                          _("Enter sends, Ctrl-Enter or Alt-Enter starts a new line, Esc stops an answer, F4 shows the source.")});
    }
    if (omitted_ > 0) {
        blocks.push_back({TranscriptBlock::Note,
                          std::string(_("Too long for the model; oldest messages not sent:")) + " " +
                              std::to_string(omitted_)});
    }
    if (!note_.empty()) {
        blocks.push_back({TranscriptBlock::Note, note_});
    }
    if (!error_.empty()) {
        blocks.push_back({TranscriptBlock::Error, error_});
    }
    transcript_->setBlocks(std::move(blocks));
    updateContext();
    drawView();
}

void ChatWindow::draw() {
    TWindow::draw();
    drawStatus();
}

std::string ChatWindow::statusText() const {
    if (turn_ && turn_->asking && turn_->next < turn_->calls.size()) {
        const std::string question = std::string(_("allow the tool?")) + " " + toolTitle(turn_->calls[turn_->next]);
        return trim(fit(question, size.x - 4));
    }
    std::string text = conversation_.model.empty() ? std::string(_("default model")) : conversation_.model;
    if (conversation_.group.active()) {
        text += "  [" + conversation_.group.name + "]";
    }
    if (turn_) {
        text += std::string("  ") + (turn_->running ? _("running a tool...") : _("answering..."));
    } else if (stream_) {
        text += std::string("  ") + (stream_->content().empty() && stream_->reasoning() ? _("thinking...")
                                                                                          : _("answering..."));
    } else if (!error_.empty()) {
        text += std::string("  ") + _("failed");
    } else if (promptTokens_ >= 0) {
        text += std::string("  ") + _("tokens") + ": " + std::to_string(promptTokens_) + " + " +
                std::to_string(completionTokens_);
    }
    if (!busy() && waitMs_ >= 0) {
        text += std::string("  ") + _("waited") + " " + formatSeconds(waitMs_);
    }
    return trim(fit(sanitize(text), size.x - 4)); // fit() pads with blanks
}

int ChatWindow::caterpillarColumn() const { return 2 + static_cast<int>(strwidth(statusText())) + 2; }

int ChatWindow::caterpillarWidth() const {
    return statusRow_ < 0 ? 0 : std::max(0, size.x - 2 - contextWidth() - caterpillarColumn());
}

void ChatWindow::drawStatus() {
    if (statusRow_ < 0) {
        shownCaterpillar_.clear();
        return; // minimized
    }
    const TColorAttr color = !busy() && !error_.empty()
                                 ? TColorAttr(TColor(TColorRGB(0xFF8080)), TColor(TColorRGB(kWindowBg)))
                                 : mapColor(6);
    const int width = size.x - 4;
    const int context = contextWidth();
    TDrawBuffer b;
    b.moveChar(0, ' ', mapColor(6), static_cast<ushort>(width));
    b.moveStr(0, fit(statusText(), width - context), color);
    if (context > 0) {
        const std::string label = std::string(contextEstimated_ ? "~" : "") + _("context");
        b.moveStr(static_cast<ushort>(width - kContextBar - 1 - strwidth(label)), label, mapColor(6));
    }
    shownCaterpillar_ = caterpillar_.frame(std::chrono::steady_clock::now(), caterpillarWidth());
    if (!shownCaterpillar_.empty()) {
        b.moveStr(static_cast<ushort>(caterpillarColumn() - 2), shownCaterpillar_,
                  TColorAttr(TColor(TColorRGB(0x65AD4B)), TColor(TColorRGB(kWindowBg))));
    }
    // Stops short of the bar, which a window does not clip out of its own lines.
    writeLine(2, static_cast<short>(statusRow_), static_cast<short>(context > 0 ? width - kContextBar : width), 1, b);
}

void ChatWindow::pickModel() {
    if (busy() || models_.empty()) {
        return;
    }
    std::vector<std::string> labels;
    int current = -1;
    for (const auto &m : models_) {
        if (m.id == conversation_.model) {
            current = static_cast<int>(labels.size());
        }
        std::string label = m.id;
        if (!m.name.empty() && m.name != m.id) {
            label += " - " + m.name;
        }
        if (m.isDefault) {
            label += std::string(" (") + _("Default") + ")";
        }
        labels.push_back(sanitize(label));
    }
    const int at = pickIndex(labels, _("Model"), current);
    if (at >= 0) {
        conversation_.model = models_[static_cast<std::size_t>(at)].id;
        note_.clear();
        update();
    }
}

void ChatWindow::copyAnswer() {
    for (auto it = conversation_.messages.rbegin(); it != conversation_.messages.rend(); ++it) {
        if (it->role == "assistant") {
            TClipboard::setText(it->content);
            note_ = _("The last answer was copied.");
            update();
            return;
        }
    }
}

void ChatWindow::saveAnswerFiles(const std::string &folder) {
    for (auto it = conversation_.messages.rbegin(); it != conversation_.messages.rend(); ++it) {
        if (it->role != "assistant") {
            continue;
        }
        const std::vector<Artifact> files = extractArtifacts(it->content);
        if (files.empty()) {
            break;
        }
        std::vector<std::string> paths;
        const std::string error = saveArtifacts(client_.settings().url,
                                                folder.empty() ? "chat-" + conversation_.id : folder, files, paths);
        if (!error.empty()) {
            note_ = std::string(_("Could not save the files:")) + " " + sanitize(error);
        } else {
            note_ = _("Saved:");
            for (const auto &path : paths) {
                note_ += "\n" + path;
            }
        }
        update();
        return;
    }
    note_ = _("The last answer contains no file.");
    update();
}

void ChatWindow::exportChat() {
    if (conversation_.messages.empty()) {
        return;
    }
    std::string out = "# " + conversation_.title + "\n";
    for (const auto &m : conversation_.messages) {
        if (m.role == "tool") {
            out += std::string("\n## ") + _("Tool") + " " + m.toolName + "\n\n~~~~\n" + m.content + "\n~~~~\n";
        } else if (!m.content.empty()) {
            out += std::string("\n## ") + (m.role == "user" ? _("You") : _("Assistant")) + messageDetails(m) +
                   "\n\n" + m.content + "\n";
        }
    }
    showSavable(_("Conversation"), out, out, "chat-" + conversation_.id + ".md");
}

void ChatWindow::handleEvent(TEvent &event) {
    if (event.what == evKeyDown) {
        const ushort key = event.keyDown.keyCode;
        if (key == kbEsc && busy()) {
            stop();
            clearEvent(event);
            return;
        }
        // The three rows of the input need no paging: it pages the transcript.
        if ((key == kbPgUp || key == kbPgDn) && current == input_) {
            transcript_->handleEvent(event);
            return;
        }
    }
    // Not a menu accelerator: a terminal window needs its F4.
    if (event.what == evKeyDown && event.keyDown.keyCode == kbF4) {
        transcript_->setFormatted(!transcript_->formatted());
        clearEvent(event);
        return;
    }
    TWindow::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    switch (event.message.command) {
    case cmChatSend:
        send();
        focusDefault();
        break;
    case cmChatStop:
        stop();
        focusDefault();
        break;
    case cmChatModel:
        pickModel();
        break;
    case cmChatGroup:
        pickGroup();
        break;
    case cmChatAllow:
    case cmChatAllowAlways:
    case cmChatDeny:
        decide(event.message.command);
        focusDefault();
        break;
    case cmChatCopy:
        copyAnswer();
        break;
    case cmChatSave:
        exportChat();
        break;
    case cmChatArtifacts:
        saveAnswerFiles();
        break;
    case cmChatSource:
        transcript_->setFormatted(!transcript_->formatted());
        break;
    default:
        return;
    }
    clearEvent(event);
}

TColorAttr ChatWindow::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(index, color) ? color : TWindow::mapColor(index);
}

} // namespace mcpracktui

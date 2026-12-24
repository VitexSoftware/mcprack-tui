#include "mcpracktui/ChatWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Results.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace mcpracktui {

namespace {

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
    const std::pair<const char *, ushort> buttons[] = {{_("Send"), cmChatSend},
                                                       {_("Stop"), cmChatStop},
                                                       {_("Model"), cmChatModel},
                                                       {_("Copy"), cmChatCopy},
                                                       {_("Save"), cmChatSave}};
    for (const auto &b : buttons) {
        TView *button = new AppButton(TRect(0, 0, 11, 2), b.first, b.second, bfNormal);
        insert(button);
        buttons_.push_back(button);
    }
    layout();
    updateTitle();
    input_->select();
    loadModels();
    update();
}

// Short windows (tiled, minimized) lose the buttons first, then input rows.
void ChatWindow::layout() {
    const int w = size.x;
    const int h = size.y;
    const bool buttons = h >= 12;
    const bool body = h >= 6;
    const int buttonsTop = buttons ? h - 3 : h - 1;
    const int inputTop = buttonsTop - (h >= 9 ? 3 : 1);
    statusRow_ = body ? inputTop - 1 : -1;
    const auto place = [](TView *view, bool visible, TRect r) {
        if (visible) {
            view->changeBounds(r);
            view->setState(sfVisible, True);
        } else {
            view->setState(sfVisible, False);
        }
    };
    place(scrollBar_, body, TRect(w - 1, 1, w, statusRow_));
    place(transcript_, body, TRect(1, 1, w - 1, statusRow_));
    place(input_, body, TRect(1, inputTop, w - 1, buttonsTop));
    const int width = std::max(4, std::min(11, (w - 2) / static_cast<int>(buttons_.size())));
    int x = 1;
    for (TView *button : buttons_) {
        place(button, buttons, TRect(x, buttonsTop, x + width, h - 1));
        x += width;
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
    if (models_.empty()) {
        error_ = _("No model is available to you.");
    }
    update();
}

void ChatWindow::send() {
    if (stream_) {
        return;
    }
    const std::string text = trim(input_->text());
    const auto &messages = conversation_.messages;
    // Enter on an empty line asks an unanswered question again.
    if (text.empty() && (messages.empty() || messages.back().role != "user")) {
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
    return stream_ ? _("answering") : "";
}

bool ChatWindow::sendPrompt(const std::string &text, Done done) {
    if (!unready().empty() || text.empty()) {
        return false;
    }
    done_ = std::move(done);
    outcome_ = {};
    outcome_.model = conversation_.model;
    sentAt_ = std::chrono::steady_clock::now();
    submit(text);
    return true;
}

void ChatWindow::reset() {
    stop();
    Conversation fresh;
    fresh.model = conversation_.model;
    conversation_ = std::move(fresh);
    input_->clear();
    caterpillar_.stop();
    error_.clear();
    note_.clear();
    omitted_ = 0;
    promptTokens_ = completionTokens_ = -1;
    updateTitle();
    update();
}

void ChatWindow::report(const std::string &error) {
    if (!done_) {
        return;
    }
    outcome_.error = error;
    outcome_.totalMs = static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::steady_clock::now() - sentAt_)
                                             .count());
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
    }
    error_.clear();
    note_.clear();
    promptTokens_ = completionTokens_ = -1;
    save();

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
    if (stream_ && done_ && outcome_.firstTextMs < 0 && !stream_->content().empty()) {
        outcome_.firstTextMs = static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                     std::chrono::steady_clock::now() - sentAt_)
                                                     .count());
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
    report(error);
    if (!stream_->content().empty()) {
        conversation_.messages.push_back({"assistant", stream_->content(), interrupted});
    }
    promptTokens_ = stream_->promptTokens();
    completionTokens_ = stream_->completionTokens();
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
    }
    transcript_ = nullptr;
    scrollBar_ = nullptr;
    input_ = nullptr;
    buttons_.clear();
    TWindow::shutDown();
}

void ChatWindow::discard() {
    discarded_ = true;
    caterpillar_.stop();
    queue_.cancel();
    report(_("conversation deleted"));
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
    title = newStr(text);
    if (frame != nullptr) {
        frame->drawView();
    }
}

// Rebuilds the transcript and the status row.
void ChatWindow::update() {
    std::vector<TranscriptBlock> blocks;
    const auto add = [&blocks](const std::string &role, const std::string &content, bool interrupted) {
        const bool user = role == "user";
        std::string name = user ? _("You") : _("Assistant");
        if (interrupted) {
            name += std::string(" (") + _("interrupted") + ")";
        }
        blocks.push_back({user ? TranscriptBlock::UserName : TranscriptBlock::AssistantName, name + ":"});
        blocks.push_back({user ? TranscriptBlock::User : TranscriptBlock::Assistant, content});
    };
    for (const auto &m : conversation_.messages) {
        add(m.role, m.content, m.interrupted);
    }
    if (stream_ && !stream_->content().empty()) {
        add("assistant", stream_->content(), false);
    }
    if (blocks.empty()) {
        blocks.push_back({TranscriptBlock::Note,
                          _("Enter sends, Ctrl-Enter or Alt-Enter starts a new line, Esc stops an answer.")});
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
    drawView();
}

void ChatWindow::draw() {
    TWindow::draw();
    drawStatus();
}

std::string ChatWindow::statusText() const {
    std::string text = conversation_.model.empty() ? std::string(_("default model")) : conversation_.model;
    if (stream_) {
        text += std::string("  ") + (stream_->content().empty() && stream_->reasoning() ? _("thinking...")
                                                                                          : _("answering..."));
    } else if (!error_.empty()) {
        text += std::string("  ") + _("failed");
    } else if (promptTokens_ >= 0) {
        text += std::string("  ") + _("tokens") + ": " + std::to_string(promptTokens_) + " + " +
                std::to_string(completionTokens_);
    }
    return trim(fit(sanitize(text), size.x - 4)); // fit() pads with blanks
}

int ChatWindow::caterpillarColumn() const { return 2 + static_cast<int>(strwidth(statusText())) + 2; }

int ChatWindow::caterpillarWidth() const {
    return statusRow_ < 0 ? 0 : std::max(0, size.x - 2 - caterpillarColumn());
}

void ChatWindow::drawStatus() {
    if (statusRow_ < 0) {
        shownCaterpillar_.clear();
        return; // minimized
    }
    const TColorAttr color = !stream_ && !error_.empty()
                                 ? TColorAttr(TColor(TColorRGB(0xFF8080)), TColor(TColorRGB(kWindowBg)))
                                 : mapColor(6);
    const int width = size.x - 4;
    TDrawBuffer b;
    b.moveChar(0, ' ', mapColor(6), static_cast<ushort>(width));
    b.moveStr(0, statusText(), color);
    shownCaterpillar_ = caterpillar_.frame(std::chrono::steady_clock::now(), caterpillarWidth());
    if (!shownCaterpillar_.empty()) {
        b.moveStr(static_cast<ushort>(caterpillarColumn() - 2), shownCaterpillar_,
                  TColorAttr(TColor(TColorRGB(0x65AD4B)), TColor(TColorRGB(kWindowBg))));
    }
    writeLine(2, static_cast<short>(statusRow_), static_cast<short>(width), 1, b);
}

void ChatWindow::pickModel() {
    if (stream_ || models_.empty()) {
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
        out += std::string("\n## ") + (m.role == "user" ? _("You") : _("Assistant")) + "\n\n" + m.content + "\n";
    }
    showSavable(_("Conversation"), out, out, "chat-" + conversation_.id + ".md");
}

void ChatWindow::handleEvent(TEvent &event) {
    if (event.what == evKeyDown) {
        const ushort key = event.keyDown.keyCode;
        if (key == kbEsc && stream_) {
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
    TWindow::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    switch (event.message.command) {
    case cmChatSend:
        send();
        input_->select();
        break;
    case cmChatStop:
        stop();
        input_->select();
        break;
    case cmChatModel:
        pickModel();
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

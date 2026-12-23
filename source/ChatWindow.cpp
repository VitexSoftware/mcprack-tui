#include "mcpracktui/ChatWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/i18n.h"

#include <algorithm>

namespace mcpracktui {

ChatWindow::ChatWindow(const TRect &bounds, ApiClient &client, Conversation conversation)
    : TWindowInit(&TWindow::initFrame),
      TWindow(bounds, "", wnNoNumber),
      client_(client),
      store_(client.settings().url),
      conversation_(std::move(conversation)) {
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
    auto &messages = conversation_.messages;
    if (text.empty()) {
        // Enter on an empty line asks an unanswered question again.
        if (messages.empty() || messages.back().role != "user") {
            return;
        }
    } else {
        if (conversation_.title.empty()) {
            conversation_.title = chatTitle(text);
            updateTitle();
        }
        messages.push_back({"user", text, false});
        input_->clear();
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
    update();
}

void ChatWindow::pump() {
    if (!queue_.busy()) {
        return;
    }
    queue_.pump(false); // several windows must not add up their waits
    if (stream_ && (stream_->content().size() != shownBytes_ || stream_->reasoning() != shownReasoning_)) {
        shownBytes_ = stream_->content().size();
        shownReasoning_ = stream_->reasoning();
        update();
    }
}

// Moves what has arrived into the conversation.
void ChatWindow::keepAnswer(bool interrupted) {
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
    keepAnswer(interrupted);
    update();
}

void ChatWindow::stop() {
    if (!stream_) {
        return;
    }
    queue_.cancel();
    keepAnswer(true);
    note_ = _("Stopped.");
    if (models_.empty()) {
        loadModels(); // it was still waiting in the cancelled queue
    }
    update();
}

void ChatWindow::shutDown() {
    queue_.cancel();
    if (stream_) {
        keepAnswer(true);
    }
    transcript_ = nullptr;
    scrollBar_ = nullptr;
    input_ = nullptr;
    buttons_.clear();
    TWindow::shutDown();
}

void ChatWindow::discard() {
    discarded_ = true;
    queue_.cancel();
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
    if (statusRow_ < 0) {
        return; // minimized
    }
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
    const TColorAttr color = !stream_ && !error_.empty()
                                 ? TColorAttr(TColor(TColorRGB(0xFF8080)), TColor(TColorRGB(kWindowBg)))
                                 : mapColor(6);
    TDrawBuffer b;
    b.moveStr(0, fit(sanitize(text), size.x - 4), color);
    writeLine(2, static_cast<short>(statusRow_), static_cast<short>(size.x - 4), 1, b);
}

void ChatWindow::pickModel() {
    if (stream_ || models_.empty()) {
        return;
    }
    std::vector<std::string> labels;
    for (const auto &m : models_) {
        std::string label = m.id;
        if (!m.name.empty() && m.name != m.id) {
            label += " - " + m.name;
        }
        if (m.isDefault) {
            label += std::string(" (") + _("Default") + ")";
        }
        labels.push_back(sanitize(label));
    }
    const int at = pickIndex(labels, _("Model"));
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

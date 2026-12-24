#include "mcpracktui/SavedChats.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/SimpleListViewer.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <ctime>

namespace mcpracktui {

namespace {

std::string when(std::int64_t time) {
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm local{};
    char text[32] = "";
    if (localtime_r(&t, &local) != nullptr) {
        std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local);
    }
    return text;
}

class SavedChatsDialog : public AppDialog {
public:
    SavedChatsDialog(const ChatStore &store, const std::function<void(const std::string &)> &closeChat)
        : TWindowInit(&TDialog::initFrame),
          AppDialog(TRect(0, 0, dialogWidth(76, TProgram::deskTop->size.x - 4),
                          dialogHeight(18, TProgram::deskTop->size.y - 2)), _("Saved chats")),
          store_(store),
          closeChat_(closeChat) {
        const int w = size.x;
        const int h = size.y;
        list_ = new SimpleListViewer(TRect(1, 1, w - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                     standardScrollBar(sbHorizontal | sbHandleKeyboard));
        insert(list_);
        insert(new AppButton(TRect(2, h - 3, 14, h - 1), _("Open"), cmChatOpen, bfDefault));
        insert(new AppButton(TRect(15, h - 3, 27, h - 1), _("Delete"), cmChatDelete, bfNormal));
        insert(new AppButton(TRect(w - 14, h - 3, w - 2, h - 1), _("Close"), cmCancel, bfNormal));
        reload();
        list_->select();
    }

    Conversation chosen;

    void handleEvent(TEvent &event) override {
        if (event.what == evKeyDown && event.keyDown.keyCode == kbDel) {
            remove();
            clearEvent(event);
            return;
        }
        TDialog::handleEvent(event);
        const bool activated = event.what == evBroadcast && event.message.command == cmListItemSelected &&
                               event.message.infoPtr == list_;
        if (activated || (event.what == evCommand && event.message.command == cmChatOpen)) {
            clearEvent(event);
            const Conversation *c = selected();
            if (c != nullptr) {
                chosen = *c;
                endModal(cmOK);
            }
        } else if (event.what == evCommand && event.message.command == cmChatDelete) {
            clearEvent(event);
            remove();
        }
    }

private:
    const Conversation *selected() const {
        const short at = list_->focused; // row 0 is the header
        return at > 0 && static_cast<std::size_t>(at) <= chats_.size() ? &chats_[static_cast<std::size_t>(at - 1)]
                                                                       : nullptr;
    }

    void reload() {
        chats_ = store_.list();
        std::vector<std::string> rows{fit(_("Changed"), 18) + _("Conversation")};
        for (const auto &c : chats_) {
            rows.push_back(fit(when(c.updated), 18) + sanitize(c.title));
        }
        if (chats_.empty()) {
            rows.push_back(_("(empty)"));
        }
        list_->setRows(std::move(rows));
    }

    void remove() {
        const Conversation *c = selected();
        if (c == nullptr ||
            !confirm(std::string(_("Delete the conversation?")) + "\n" + sanitize(c->title))) {
            return;
        }
        const std::string id = c->id;
        closeChat_(id); // an open window would save it again
        const std::string error = store_.remove(id);
        if (!error.empty()) {
            showError(error);
        }
        reload();
    }

    const ChatStore &store_;
    std::function<void(const std::string &)> closeChat_;
    SimpleListViewer *list_ = nullptr;
    std::vector<Conversation> chats_;
};

} // namespace

bool pickSavedChat(const ChatStore &store, const std::function<void(const std::string &)> &closeChat,
                   Conversation &chosen) {
    auto *dialog = new SavedChatsDialog(store, closeChat);
    TView *valid = TProgram::application->validView(dialog);
    if (valid == nullptr) {
        return false;
    }
    const bool ok = TProgram::deskTop->execView(dialog) == cmOK;
    if (ok) {
        chosen = dialog->chosen;
    }
    TObject::destroy(dialog);
    return ok;
}

} // namespace mcpracktui

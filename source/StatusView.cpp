#include "mcpracktui/StatusView.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

namespace mcpracktui {

namespace {
enum Line : std::size_t { kUrl, kHealth, kUser, kRole, kMfa, kServers, kModels, kSkills, kClient, kLlm, kPending, kLines };
} // namespace

StatusView::StatusView(ApiClient &client, AsyncApiQueue &queue, std::function<void(const ApiResponse &)> onUser)
    : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, dialogWidth(70, std::min(110, TProgram::deskTop->size.x - 4)), 17), _("mcprack status")), client_(client), queue_(queue), onUser_(std::move(onUser)) {
    list_ = new SimpleListViewer(TRect(2, 2, size.x - 3, 13), standardScrollBar(sbVertical | sbHandleKeyboard),
                                 standardScrollBar(sbHorizontal | sbHandleKeyboard));
    insert(list_);
    insert(new AppButton(TRect(2, 14, 16, 16), _("Refresh"), cmEntityRefresh, bfNormal));
    insert(new AppButton(TRect(18, 14, 34, 16), _("Connection..."), cmConnection, bfNormal));
    insert(new AppButton(TRect(size.x - 17, 14, size.x - 3, 16), _("Close"), cmCancel, bfDefault));
    list_->select();
    reload();
}

void StatusView::set(std::size_t line, const std::string &value) {
    lines_[line].second = sanitize(value);
    show();
}

void StatusView::show() {
    std::vector<std::string> rows;
    for (const auto &l : lines_) {
        if (!l.first.empty()) {
            rows.push_back(fit(l.first, 22) + " " + l.second);
        }
    }
    list_->setRows(std::move(rows));
    list_->focusItem(0);
}

void StatusView::ask(ApiRequest request, std::function<void(const ApiResponse &)> done) {
    const std::weak_ptr<int> alive = alive_;
    queue_.enqueue(client_, std::move(request), [alive, done](const ApiResponse &r) {
        if (!alive.expired()) {
            done(r);
        }
    });
}

void StatusView::reload() {
    alive_ = std::make_shared<int>(0);
    lines_.assign(kLines, {});
    lines_[kUrl] = {"URL", client_.settings().url};
    lines_[kHealth] = {_("Server"), "..."};
    lines_[kUser] = {_("User"), "..."};
    lines_[kRole] = {_("Role"), "..."};
    lines_[kMfa] = {_("Two-factor login"), "..."};
    lines_[kServers] = {_("MCP servers"), "..."};
    lines_[kModels] = {_("LLM models"), "..."};
    lines_[kSkills] = {_("Agent Skills"), "..."};
    lines_[kClient] = {_("Recommended client"), "..."};
    lines_[kLlm] = {_("Recommended LLM"), "..."};
    show();

    ask({"GET", "/health", nullptr, true}, [this](const ApiResponse &r) {
        const std::string state = jsonToString(jsonAt(r.data, "status"));
        set(kHealth, state.empty() ? r.error : state);
    });
    ask({"GET", "/me", nullptr, false}, [this](const ApiResponse &r) {
        onUser_(r);
        if (!r.ok) {
            set(kUser, r.error);
            set(kRole, "");
            set(kMfa, "");
            return;
        }
        const std::string name = jsonToString(jsonAt(r.data, "display_name"));
        const std::string login = jsonToString(jsonAt(r.data, "username"));
        const bool admin = jsonToBool(r.data, "is_admin");
        set(kUser, name.empty() || name == login ? login : login + " (" + name + ")");
        set(kRole, admin ? _("administrator") : _("user"));
        set(kMfa, jsonToBool(r.data, "mfa_enabled") ? _("on") : _("off"));
        if (admin) {
            lines_[kPending] = {_("Pending requests"), "..."};
            ask({"GET", "/admin/access-requests?per_page=1", nullptr, false}, [this](const ApiResponse &a) {
                set(kPending, a.ok ? std::to_string(jsonToInt(a.pagination, "total")) : a.error);
            });
        }
    });
    ask({"GET", "/me/catalog", nullptr, false}, [this](const ApiResponse &r) {
        if (!r.ok) {
            set(kServers, r.error);
            return;
        }
        int allowed = 0;
        int selected = 0;
        for (const auto &s : r.data) {
            allowed += jsonToBool(s, "permitted") && jsonToBool(s, "enabled") ? 1 : 0;
            selected += jsonToBool(s, "selected") ? 1 : 0;
        }
        set(kServers, std::string(_("subscribed")) + " " + std::to_string(selected) + ", " + _("allowed") + " " +
                          std::to_string(allowed) + ", " + _("in the catalog") + " " + std::to_string(r.data.size()));
    });
    ask({"GET", "/me/llm/models", nullptr, false}, [this](const ApiResponse &r) {
        set(kModels, !r.ok              ? r.error
                     : r.data.is_array() ? std::string(_("available")) + " " + std::to_string(r.data.size())
                                         : std::string(_("The server returned an unexpected answer.")));
    });
    ask({"GET", "/me/skill-selections", nullptr, false}, [this](const ApiResponse &r) {
        if (!r.ok || !r.data.is_array()) {
            set(kSkills, r.ok ? std::string(_("The server returned an unexpected answer.")) : r.error);
            return;
        }
        int selected = 0;
        for (const auto &s : r.data) {
            selected += jsonToBool(s, "selected") ? 1 : 0;
        }
        set(kSkills, std::string(_("selected")) + " " + std::to_string(selected) + ", " + _("available") + " " +
                         std::to_string(r.data.size()));
    });
    ask({"GET", "/me/agent", nullptr, false}, [this](const ApiResponse &r) {
        const auto llm = jsonAt(r.data, "llm");
        set(kClient, r.ok ? jsonToString(jsonAt(r.data, "recommended_client")) : r.error);
        const std::string model = jsonToString(jsonAt(llm, "model"));
        set(kLlm, !r.ok ? "" : model.empty() ? "-" : model);
    });
}

void StatusView::handleEvent(TEvent &event) {
    if (event.what == evCommand && event.message.command == cmConnection) {
        // Let the application open it, after this dialog is gone.
        endModal(cmConnection);
        clearEvent(event);
        return;
    }
    TDialog::handleEvent(event);
    if (event.what == evCommand && event.message.command == cmEntityRefresh) {
        clearEvent(event);
        reload();
    }
}

} // namespace mcpracktui

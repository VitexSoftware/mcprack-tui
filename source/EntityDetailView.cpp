#include "mcpracktui/EntityDetailView.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

#include <sstream>

namespace mcpracktui {

EntityDetailView::EntityDetailView(ApiClient &client, const EntityDef &def, nlohmann::json row)
    : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, dialogWidth(76, TProgram::deskTop->size.x - 4), TProgram::deskTop->size.y - 1), def.name + ": " + describeRow(def.rowName, row)),
      client_(client),
      def_(def),
      row_(std::move(row)) {
    makeMaximizable(*this);
    const int h = size.y;
    fields_ = new SimpleListViewer(TRect(1, 1, size.x - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                   standardScrollBar(sbHorizontal | sbHandleKeyboard));
    growFill(fields_);
    insert(fields_);
    int x = 2;
    const auto add = [&](const char *title, ushort command, bool present) {
        if (present) {
            TView *b = new AppButton(TRect(x, h - 3, x + 14, h - 1), title, command, bfNormal);
            stickBottom(b);
            insert(b);
            x += 15;
        }
    };
    add(_("Refresh"), cmEntityRefresh, !def_.getPath.empty());
    add(_("Edit"), cmEntityEdit, !def_.updatePath.empty() && !def_.getPath.empty());
    add(_("Actions"), cmEntityActionsMenu, !def_.actions.empty());
    TView *close = new AppButton(TRect(size.x - 16, h - 3, size.x - 2, h - 1), _("Close"), cmCancel, bfDefault);
    stickCorner(close);
    insert(close);
    fields_->select();
    if (!def_.getPath.empty()) {
        const ApiResponse r = client_.get(expandPath(def_.getPath, row_));
        if (r.ok) {
            row_ = r.data;
        }
    }
    show();
}

bool EntityDetailView::reload() {
    ApiResponse r;
    if (def_.getPath.empty() || !callApi(client_, {"GET", expandPath(def_.getPath, row_), nullptr, false}, &r)) {
        return false;
    }
    row_ = std::move(r.data);
    show();
    return true;
}

void EntityDetailView::show() {
    std::vector<std::string> lines;
    int keys = 0;
    for (auto it = row_.begin(); it != row_.end(); ++it) {
        keys = std::max(keys, static_cast<int>(strwidth(sanitize(it.key()))));
    }
    for (auto it = row_.begin(); it != row_.end(); ++it) {
        const std::string label = fit(sanitize(it.key()), std::min(keys, 40)) + " ";
        if (it.value().is_structured() && !it.value().empty()) {
            lines.push_back(label);
            std::istringstream in(it.value().dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
            std::string line;
            while (std::getline(in, line)) {
                lines.push_back("    " + sanitize(line));
            }
        } else {
            lines.push_back(label + sanitize(jsonToString(it.value())));
        }
    }
    fields_->setRows(std::move(lines));
    fields_->focusItem(0);
}

void EntityDetailView::handleEvent(TEvent &event) {
    if (event.what == evKeyDown && event.keyDown.keyCode == kbF2) {
        event.what = evCommand;
        event.message.command = cmEntityActionsMenu;
    }
    TDialog::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    switch (event.message.command) {
    case cmEntityRefresh:
        clearEvent(event);
        reload();
        break;
    case cmEntityEdit:
        clearEvent(event);
        if (editEntity(client_, def_, row_)) {
            reload();
        }
        break;
    case cmEntityActionsMenu:
        clearEvent(event);
        // Without a detail endpoint the data shown here is stale after a
        // change, so go back to the list, which reloads itself.
        if (chooseAction(client_, def_, row_) && !reload()) {
            endModal(cmOK);
        }
        break;
    default:
        break;
    }
}

} // namespace mcpracktui

#include "mcpracktui/EntityListView.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/EntityDetailView.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cwctype>

namespace mcpracktui {

namespace {

std::string lower(const std::string &s) {
    std::wstring wide(s.size() + 1, L'\0');
    const std::size_t n = std::mbstowcs(&wide[0], s.c_str(), wide.size());
    if (n == static_cast<std::size_t>(-1)) {
        return s;
    }
    wide.resize(n);
    for (auto &c : wide) {
        c = static_cast<wchar_t>(std::towlower(static_cast<std::wint_t>(c)));
    }
    std::string out(n * 4 + 1, '\0');
    const std::size_t m = std::wcstombs(&out[0], wide.c_str(), out.size());
    out.resize(m == static_cast<std::size_t>(-1) ? 0 : m);
    return out;
}

} // namespace

EntityListView::EntityListView(const TRect &bounds, ApiClient &client, AsyncApiQueue &queue, const EntityDef &def)
    : TWindowInit(&TWindow::initFrame),
      TWindow(bounds, def.name, wnNoNumber),
      client_(client),
      queue_(queue),
      def_(def),
      switchAt_(def.switches.size(), 0) {
    options |= ofTileable;
    const int w = size.x;
    const int h = size.y;

    insert(new TLabel(TRect(1, 2, 10, 3), _("Filter"), nullptr));
    filterInput_ = new tvw::SearchLine(TRect(10, 2, w - 2, 3), "", 79);
    filterInput_->onChange = [this](const std::string &text) {
        filter_ = trim(text);
        showRows();
    };
    growWide(filterInput_);
    insert(filterInput_);

    list_ = new SimpleListViewer(TRect(1, 4, w - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                 standardScrollBar(sbHorizontal | sbHandleKeyboard));
    growFill(list_);
    insert(list_);

    int x = 1;
    const auto addButton = [&](const char *title, ushort command, bool present) {
        if (present) {
            TView *b = new AppButton(TRect(x, h - 3, x + 11, h - 1), title, command, bfNormal);
            stickBottom(b);
            insert(b);
            x += 11;
        }
    };
    addButton(_("Refresh"), cmEntityRefresh, true);
    addButton(_("Chat"), cmEntityChat, def_.chat);
    addButton(_("Chat all"), cmEntityChatAll, def_.chat);
    addButton(_("New"), cmEntityNew, !def_.createPath.empty());
    addButton(_("Edit"), cmEntityEdit, !def_.updatePath.empty());
    addButton(_("Delete"), cmEntityDelete, !def_.deletePath.empty());
    addButton(_("Actions"), cmEntityActionsMenu, !def_.actions.empty());
    addButton(_("Prev"), cmEntityPrevPage, def_.paginated);
    addButton(_("Next"), cmEntityNextPage, def_.paginated);

    list_->select();
    refresh();
}

void EntityListView::changeBounds(const TRect &bounds) {
    TWindow::changeBounds(bounds);
    if (!rows_.empty()) {
        showRows(); // the columns follow the width
    }
}

void EntityListView::draw() {
    TWindow::draw();
    std::string text;
    bool failed = false;
    if (loading_) {
        text = _("Loading...");
    } else if (!error_.empty()) {
        text = error_;
        failed = true;
    } else {
        text = std::to_string(visible_.size()) + " / " + std::to_string(total_);
        if (pages_ > 1) {
            text += "  " + std::string(_("page")) + " " + std::to_string(page_) + "/" + std::to_string(pages_);
            if (!filter_.empty()) {
                text += "  " + std::string(_("(filter: this page only)"));
            }
        }
    }
    if (def_.chat && !loading_ && error_.empty()) {
        text += "  " + std::string(_("checked")) + ": " +
                std::to_string(checkedModels(rows_, visible_, unchecked_).size());
    }
    for (std::size_t i = 0; i < def_.switches.size(); ++i) {
        const auto &s = def_.switches[i];
        const std::string &value = s.values[switchAt_[i]];
        text += "  [" + std::string(1, s.hotkey) + "] " + s.label + ": " + (value.empty() ? "-" : value == "on" ? _("yes") : value);
    }
    TDrawBuffer b;
    const TColorAttr color = failed ? TColorAttr(TColor(TColorRGB(0xFF8080)), TColor(TColorRGB(kWindowBg))) : mapColor(6);
    b.moveStr(0, fit(sanitize(text), size.x - 4), color);
    writeLine(2, 1, static_cast<ushort>(size.x - 4), 1, b);
}

void EntityListView::refresh() {
    if (loading_) {
        return;
    }
    loading_ = true;
    std::string path = def_.listPath;
    char separator = '?';
    const auto add = [&](const std::string &key, const std::string &value) {
        path += separator + key + "=" + urlEncode(value);
        separator = '&';
    };
    if (def_.paginated) {
        add("page", std::to_string(page_));
        add("per_page", "100");
    }
    for (std::size_t i = 0; i < def_.switches.size(); ++i) {
        const std::string &value = def_.switches[i].values[switchAt_[i]];
        if (!value.empty()) {
            add(def_.switches[i].parameter, value);
        }
    }
    const std::weak_ptr<int> alive = alive_;
    queue_.enqueue(client_, {"GET", path, nullptr, false}, [this, alive](const ApiResponse &response) {
        if (!alive.expired()) {
            applyResponse(response);
        }
    });
    drawView();
}

void EntityListView::applyResponse(const ApiResponse &response) {
    loading_ = false;
    rows_.clear();
    error_ = response.error;
    if (response.ok) {
        if (response.data.is_array()) {
            rows_.assign(response.data.begin(), response.data.end());
        } else {
            error_ = _("The server returned an unexpected answer.");
        }
        pages_ = std::max(1, jsonToInt(response.pagination, "pages", 1));
        total_ = jsonToInt(response.pagination, "total", static_cast<int>(rows_.size()));
        if (page_ > pages_) { // the last row of the last page was deleted
            page_ = pages_;
            refresh();
            return;
        }
    }
    showRows();
}

void EntityListView::showRows() {
    const short at = list_->focused;
    const std::string needle = lower(filter_);
    // The list draws from its second cell.
    const int boxWidth = def_.chat ? 4 : 0;
    const std::vector<int> widths = columnWidths(def_, rows_, list_->size.x - 1 - boxWidth);
    std::vector<std::string> lines{formatHeader(def_, widths)};
    visible_.clear();
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const std::string line = formatRow(def_, rows_[i], widths);
        // Search whole values, not only what fits into the columns.
        std::string hay;
        for (const auto &c : def_.columns) {
            hay += "\n" + jsonToString(jsonAt(rows_[i], c.key));
        }
        if (needle.empty() || lower(hay).find(needle) != std::string::npos) {
            visible_.push_back(i);
            const bool off = unchecked_.count(jsonToString(jsonAt(rows_[i], "id"))) != 0;
            lines.push_back(def_.chat ? (off ? "[ ] " : "[X] ") + line : line);
        }
    }
    if (def_.chat) {
        lines.front() = (allChecked() ? "[X] " : "[ ] ") + lines.front();
    }
    const auto count = static_cast<short>(lines.size());
    list_->setRows(std::move(lines));
    if (at > 1 && count > 1) {
        list_->focusItem(std::min<short>(at, count - 1));
    }
    drawView();
}

nlohmann::json EntityListView::selectedRow() const {
    const short at = list_->focused;
    if (loading_ || at <= 0 || static_cast<std::size_t>(at) > visible_.size()) {
        return {};
    }
    return rows_[visible_[static_cast<std::size_t>(at - 1)]];
}

void EntityListView::turnPage(int delta) {
    const int next = page_ + delta;
    if (!loading_ && next >= 1 && next <= pages_) {
        page_ = next;
        list_->focusItem(0);
        refresh();
    }
}

void EntityListView::openActions() {
    const auto row = selectedRow();
    if (!row.is_null() && chooseAction(client_, def_, row)) {
        refresh();
    }
}

// The application owns the chat windows.
void EntityListView::openChat() {
    const auto row = selectedRow();
    if (row.is_null()) {
        return;
    }
    std::string model = jsonToString(jsonAt(row, "id"));
    if (!model.empty()) {
        message(TProgram::application, evCommand, cmChatWithModel, &model);
    }
}

void EntityListView::openChats() {
    if (loading_) {
        return;
    }
    std::vector<std::string> models = checkedModels(rows_, visible_, unchecked_);
    if (models.empty()) {
        showInfo(_("No model is checked."));
        return;
    }
    if (models.size() > 8 &&
        !confirm(std::string(_("Open this many chat windows?")) + " " + std::to_string(models.size()))) {
        return;
    }
    message(TProgram::application, evCommand, cmChatWithModels, &models);
}

bool EntityListView::allChecked() const {
    return !visible_.empty() && checkedModels(rows_, visible_, unchecked_).size() == visible_.size();
}

// Row 0 is the header: it switches all the shown rows.
void EntityListView::toggleCheck(short row) {
    if (loading_ || row < 0 || static_cast<std::size_t>(row) > visible_.size()) {
        return;
    }
    const bool all = allChecked();
    for (std::size_t i = 0; i < visible_.size(); ++i) {
        if (row != 0 && static_cast<std::size_t>(row) != i + 1) {
            continue;
        }
        const std::string id = jsonToString(jsonAt(rows_[visible_[i]], "id"));
        const bool check = row == 0 ? !all : unchecked_.count(id) != 0;
        if (check) {
            unchecked_.erase(id);
        } else {
            unchecked_.insert(id);
        }
    }
    const short top = list_->topItem;
    showRows();
    list_->topItem = top;
    list_->focusItem(row);
    list_->drawView();
}

// A click on the check box of a row; the rest of the row behaves as ever.
bool EntityListView::clickedCheckBox(TEvent &event) {
    // The first click into an inactive window only activates it.
    if (!def_.chat || (state & sfSelected) == 0 || event.what != evMouseDown ||
        (event.mouse.buttons & mbLeftButton) == 0 || !list_->mouseInView(event.mouse.where)) {
        return false;
    }
    const TPoint at = list_->makeLocal(event.mouse.where);
    const int cell = at.x - 1 + (list_->hScrollBar != nullptr ? list_->hScrollBar->value : 0);
    const int row = list_->topItem + at.y;
    if (at.x < 1 || cell >= 3 || row >= list_->range) {
        return false;
    }
    list_->select();
    toggleCheck(static_cast<short>(row));
    return true;
}

// Shortcuts of a focused list. They run before the buttons get the key, so
// they do not depend on the hot letters of the current translation.
bool EntityListView::handleKey(const KeyDownEvent &key) {
    if (key.keyCode == kbF2) {
        openActions();
        return true;
    }
    if (current == filterInput_) {
        if (key.keyCode == kbEnter) {
            filter_ = trim(filterInput_->data);
            showRows();
            list_->select();
            return true;
        }
        return false;
    }
    if (current != list_) {
        return false;
    }
    const auto row = selectedRow();
    switch (key.keyCode) {
    case kbEnter:
        if (!row.is_null()) {
            runDialog(new EntityDetailView(client_, def_, row));
            refresh();
        }
        return true;
    case kbIns:
    case kbDel:
        break;
    default:
        if ((key.controlKeyState & (kbCtrlShift | kbAltShift)) != 0) {
            return false;
        }
    }
    const char ch = key.keyCode == kbIns ? 'n' : key.keyCode == kbDel ? 'd' : static_cast<char>(key.charScan.charCode);
    for (std::size_t i = 0; i < def_.switches.size(); ++i) {
        if (def_.switches[i].hotkey == ch) {
            if (!loading_) {
                switchAt_[i] = (switchAt_[i] + 1) % def_.switches[i].values.size();
                page_ = 1;
                refresh();
            }
            return true;
        }
    }
    bool changed = false;
    switch (ch) {
    case '/':
        filterInput_->select();
        return true;
    case 'r':
        refresh();
        return true;
    case 'i':
        openActions();
        return true;
    case ' ':
        if (!def_.chat) {
            return false; // the list opens the detail
        }
        toggleCheck(list_->focused);
        break;
    case 'a':
        if (!def_.chat) {
            return false;
        }
        openChats();
        break;
    case 'c':
        if (!def_.chat) {
            return false;
        }
        openChat();
        break;
    case 'n':
        changed = createEntity(client_, def_);
        break;
    case 'e':
        changed = !row.is_null() && editEntity(client_, def_, row);
        break;
    case 'd':
        changed = !row.is_null() && deleteEntity(client_, def_, row);
        break;
    case '\0':
        return false;
    default: {
        const auto a = std::find_if(def_.actions.begin(), def_.actions.end(),
                                    [ch](const EntityAction &x) { return x.hotkey == ch; });
        if (a == def_.actions.end()) {
            return false;
        }
        changed = !row.is_null() && a->run(client_, row);
    }
    }
    if (changed) {
        refresh();
    }
    return true;
}

void EntityListView::handleEvent(TEvent &event) {
    if (event.what == evKeyDown && handleKey(event.keyDown)) {
        clearEvent(event);
        return;
    }
    if (clickedCheckBox(event)) {
        clearEvent(event);
        return;
    }
    if (event.what == evBroadcast && event.message.command == cmListItemSelected &&
        event.message.infoPtr == list_) {
        clearEvent(event);
        const auto row = selectedRow();
        if (!row.is_null()) {
            runDialog(new EntityDetailView(client_, def_, row));
            refresh();
        }
        return;
    }
    TWindow::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    const auto row = selectedRow();
    bool changed = false;
    switch (event.message.command) {
    case cmEntityRefresh:
        changed = true;
        break;
    case cmEntityNew:
        changed = createEntity(client_, def_);
        break;
    case cmEntityEdit:
        changed = !row.is_null() && editEntity(client_, def_, row);
        break;
    case cmEntityDelete:
        changed = !row.is_null() && deleteEntity(client_, def_, row);
        break;
    case cmEntityActionsMenu:
        openActions();
        break;
    case cmEntityChat:
        openChat();
        break;
    case cmEntityChatAll:
        openChats();
        break;
    case cmEntityPrevPage:
        turnPage(-1);
        break;
    case cmEntityNextPage:
        turnPage(1);
        break;
    default:
        return;
    }
    clearEvent(event);
    if (changed) {
        refresh();
    }
}

TColorAttr EntityListView::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(index, color) ? color : TWindow::mapColor(index);
}

} // namespace mcpracktui

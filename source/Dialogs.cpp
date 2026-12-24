#include "mcpracktui/Dialogs.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/SimpleListViewer.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace mcpracktui {

ushort runDialog(TDialog *dialog) {
    return TProgram::application->executeDialog(dialog);
}

int dialogWidth(int minimum, int wanted) {
    return std::max(minimum, std::min<int>(wanted, TProgram::deskTop->size.x));
}

int dialogHeight(int minimum, int wanted) {
    return std::max(minimum, std::min<int>(wanted, TProgram::deskTop->size.y));
}

int widestLine(const std::vector<std::string> &lines) {
    int widest = 0;
    for (const auto &line : lines) {
        widest = std::max(widest, static_cast<int>(strwidth(line)));
    }
    return widest;
}

std::string fit(const std::string &text, int width) {
    std::string out;
    int used = 0;
    for (std::size_t i = 0; i < text.size() && used < width;) {
        std::size_t next = i + 1;
        while (next < text.size() && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) {
            ++next;
        }
        const std::string cell = text.substr(i, next - i);
        const int w = strwidth(cell);
        if (used + w > width) {
            break;
        }
        out += cell;
        used += w;
        i = next;
    }
    return out + std::string(static_cast<std::size_t>(width - used), ' ');
}

std::vector<std::string> wrap(const std::string &text, int width) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string paragraph;
    while (std::getline(in, paragraph)) {
        std::string line;
        std::istringstream words(sanitize(paragraph));
        std::string word;
        while (words >> word) {
            while (strwidth(word) > width) { // e.g. a long URL
                if (!line.empty()) {
                    lines.push_back(line);
                    line.clear();
                }
                const std::string head = trim(fit(word, width));
                lines.push_back(head);
                word = word.substr(head.size());
            }
            if (!line.empty() && strwidth(line) + 1 + strwidth(word) > width) {
                lines.push_back(line);
                line.clear();
            }
            line += (line.empty() ? "" : " ") + word;
        }
        lines.push_back(line);
    }
    return lines;
}

namespace {

std::vector<std::string> splitLines(const std::string &body) {
    std::vector<std::string> lines;
    std::istringstream in(body);
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(sanitize(line));
    }
    if (lines.empty()) {
        lines.push_back(_("(empty)"));
    }
    return lines;
}

TView *addButton(TGroup &group, const TRect &r, const char *title, ushort command, ushort flags, bool right = false) {
    TView *b = new AppButton(r, title, command, flags);
    if (right) {
        stickCorner(b);
    } else {
        stickBottom(b);
    }
    group.insert(b);
    return b;
}

ushort message(const std::string &title, const std::string &text, bool question) {
    // Long lines, such as paths, get up to 96 cells before they are broken.
    const int longest = widestLine(splitLines(text));
    const int width = dialogWidth(66, std::min(longest, 96) + 6);
    auto lines = wrap(text, width - 6);
    const int room = std::max(1, TProgram::deskTop->size.y - 6);
    if (static_cast<int>(lines.size()) > room) {
        lines.resize(static_cast<std::size_t>(room));
        lines.back() = "...";
    }
    const int h = static_cast<int>(lines.size());
    auto *d = new AppDialog(TRect(0, 0, width, h + 6), title);
    for (int i = 0; i < h; ++i) {
        // A leading \003 would centre the line; sanitize() removed those.
        d->insert(new TStaticText(TRect(3, 2 + i, width - 3, 3 + i), lines[static_cast<std::size_t>(i)]));
    }
    if (question) {
        addButton(*d, TRect(width / 2 - 15, h + 3, width / 2 - 1, h + 5), _("~Y~es"), cmYes, bfNormal);
        addButton(*d, TRect(width / 2 + 1, h + 3, width / 2 + 15, h + 5), _("~N~o"), cmNo, bfDefault)->select();
    } else {
        addButton(*d, TRect(width / 2 - 7, h + 3, width / 2 + 7, h + 5), _("~O~K"), cmOK, bfDefault);
    }
    return runDialog(d);
}

class TextDialog : public AppDialog {
public:
    TextDialog(const std::string &title, const std::string &body, std::string content, std::string filename)
        : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, dialogWidth(78, widestLine(splitLines(body)) + 4), TProgram::deskTop->size.y), title),
          content_(std::move(content)),
          filename_(std::move(filename)) {
        makeMaximizable(*this);
        const int h = size.y;
        auto *viewer = new SimpleListViewer(TRect(1, 1, size.x - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                            standardScrollBar(sbHorizontal | sbHandleKeyboard));
        growFill(viewer);
        insert(viewer);
        viewer->setRows(splitLines(body));
        viewer->focusItem(0);
        if (!content_.empty()) {
            addButton(*this, TRect(2, h - 3, 22, h - 1), _("~S~ave to file"), cmSaveToFile, bfNormal);
        }
        addButton(*this, TRect(size.x - 16, h - 3, size.x - 2, h - 1), _("Close"), cmCancel, bfDefault, true);
        viewer->select();
    }

    void handleEvent(TEvent &event) override {
        TDialog::handleEvent(event);
        if (event.what == evCommand && event.message.command == cmSaveToFile) {
            save();
            clearEvent(event);
        }
    }

private:
    void save() {
        std::string path = defaultExportPath(filename_);
        if (!promptText(_("Save to file"), _("File"), path) || trim(path).empty()) {
            return;
        }
        path = expandHome(trim(path));
        std::error_code ec;
        if (std::filesystem::exists(path, ec) &&
            !confirm(path + "\n" +
                     _("The file exists. Its whole content will be replaced, not merged. Continue?"))) {
            return;
        }
        const std::string error = writePrivateFile(path, content_);
        if (error.empty()) {
            showInfo(std::string(_("Saved, readable only by you:")) + "\n" + path);
        } else {
            showError(path + ": " + error);
        }
    }

    std::string content_;
    std::string filename_;
};

class PickDialog : public AppDialog {
public:
    PickDialog(const std::vector<std::string> &labels, const std::string &title, int current, int &result)
        : TWindowInit(&TDialog::initFrame),
          AppDialog(TRect(0, 0, dialogWidth(64, widestLine(labels) + 6),
                          dialogHeight(20, static_cast<int>(labels.size()) + 7)),
                    title),
          result_(result) {
        const int w = size.x;
        const int h = size.y;
        list_ = new SimpleListViewer(TRect(2, 2, w - 3, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard));
        insert(list_);
        std::vector<std::string> rows{_("Choose an item")};
        rows.insert(rows.end(), labels.begin(), labels.end());
        list_->setRows(std::move(rows));
        if (current >= 0 && current < static_cast<int>(labels.size())) {
            list_->focusItem(static_cast<short>(current + 1));
        }
        addButton(*this, TRect(2, h - 3, 16, h - 1), _("~O~K"), cmOK, bfDefault);
        addButton(*this, TRect(w - 17, h - 3, w - 3, h - 1), _("Cancel"), cmCancel, bfNormal);
        list_->select();
    }

    void handleEvent(TEvent &event) override {
        const bool chosen = (event.what == evCommand && event.message.command == cmOK) ||
                            (event.what == evBroadcast && event.message.command == cmListItemSelected);
        if (chosen) {
            if (list_->focused > 0) {
                result_ = list_->focused - 1;
                endModal(cmOK);
            }
            clearEvent(event);
            return;
        }
        TDialog::handleEvent(event);
    }

private:
    SimpleListViewer *list_;
    int &result_;
};

int widestLabel(const std::vector<CheckItem> &items) {
    int widest = 0;
    for (const auto &item : items) {
        widest = std::max(widest, static_cast<int>(strwidth(sanitize(item.label))));
    }
    return widest;
}

// One click switches the row under the mouse, as a check box does; the stock
// list only focuses it and waits for a double click.
class CheckViewer : public SimpleListViewer {
public:
    using SimpleListViewer::SimpleListViewer;

    void handleEvent(TEvent &event) override {
        if (event.what == evMouseDown && (event.mouse.buttons & mbLeftButton) != 0) {
            TView::handleEvent(event); // takes the focus
            const short row = static_cast<short>(topItem + makeLocal(event.mouse.where).y);
            if (row >= 0 && row < range) {
                focusItem(row);
                selectItem(row);
            }
            clearEvent(event);
            return;
        }
        SimpleListViewer::handleEvent(event);
    }
};

class ChecklistDialog : public AppDialog {
public:
    ChecklistDialog(const std::string &title, std::vector<CheckItem> &items)
        : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, dialogWidth(72, widestLabel(items) + 10), TProgram::deskTop->size.y), title),
          items_(items) {
        const int h = size.y;
        list_ = new CheckViewer(TRect(2, 2, size.x - 3, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard));
        insert(list_);
        addButton(*this, TRect(2, h - 3, 16, h - 1), _("~S~ave"), cmOK, bfDefault);
        addButton(*this, TRect(18, h - 3, 32, h - 1), _("~A~ll"), cmCheckAll, bfNormal);
        addButton(*this, TRect(34, h - 3, 48, h - 1), _("~N~one"), cmCheckNone, bfNormal);
        addButton(*this, TRect(size.x - 17, h - 3, size.x - 3, h - 1), _("Cancel"), cmCancel, bfNormal);
        list_->select();
        show();
    }

    void handleEvent(TEvent &event) override {
        if (event.what == evBroadcast && event.message.command == cmListItemSelected) {
            const short at = list_->focused;
            if (at > 0) {
                auto &item = items_[static_cast<std::size_t>(at - 1)];
                item.checked = !item.checked;
                show();
            }
            clearEvent(event);
            return;
        }
        TDialog::handleEvent(event);
        if (event.what == evCommand &&
            (event.message.command == cmCheckAll || event.message.command == cmCheckNone)) {
            for (auto &item : items_) {
                item.checked = event.message.command == cmCheckAll;
            }
            show();
            clearEvent(event);
        }
    }

private:
    void show() {
        const short at = list_->focused;
        const short top = list_->topItem;
        std::vector<std::string> rows{_("Space switches the item")};
        for (const auto &item : items_) {
            rows.push_back((item.checked ? "[x] " : "[ ] ") + sanitize(item.label));
        }
        list_->setRows(std::move(rows));
        if (at > 0) {
            list_->topItem = top;
            list_->focusItem(at);
            list_->drawView();
        }
    }

    std::vector<CheckItem> &items_;
    SimpleListViewer *list_;
};

} // namespace

void showError(const std::string &text) {
    message(_("Error"), text, false);
}

void showInfo(const std::string &text) {
    message(_("Information"), text, false);
}

bool confirm(const std::string &question) {
    return message(_("Confirm"), question, true) == cmYes;
}

void showText(const std::string &title, const std::string &body) {
    runDialog(new TextDialog(title, body, "", ""));
}

void showSavable(const std::string &title, const std::string &body, const std::string &content,
                 const std::string &filename) {
    runDialog(new TextDialog(title, body, content, filename));
}

int pickIndex(const std::vector<std::string> &labels, const std::string &title, int current) {
    int result = -1;
    return runDialog(new PickDialog(labels, title, current, result)) == cmOK ? result : -1;
}

nlohmann::json pickRow(const ApiClient &client, const std::string &path, const std::string &title) {
    const ApiResponse r = client.fetchAll(path);
    if (!r.ok) {
        showError(r.error);
        return {};
    }
    std::vector<std::string> labels;
    for (const auto &row : r.data) {
        std::string name;
        for (const char *key : {"name", "username"}) {
            if (name.empty()) {
                name = jsonToString(jsonAt(row, key));
            }
        }
        const std::string label = jsonToString(jsonAt(row, "label"));
        labels.push_back(sanitize(fit(jsonToString(jsonAt(row, "id")), 5) + " " + name +
                                  (label.empty() || label == name ? "" : "  (" + label + ")")));
    }
    if (labels.empty()) {
        showInfo(_("There is nothing to choose from."));
        return {};
    }
    const int i = pickIndex(labels, title);
    return i < 0 ? nlohmann::json() : r.data[static_cast<std::size_t>(i)];
}

bool runChecklist(const std::string &title, std::vector<CheckItem> &items) {
    if (items.empty()) {
        showInfo(_("There is nothing to choose from."));
        return false;
    }
    return runDialog(new ChecklistDialog(title, items)) == cmOK;
}

bool callApi(const ApiClient &client, const ApiRequest &request, ApiResponse *response) {
    ApiResponse r = client.request(request);
    if (!r.ok) {
        showError(r.error);
        return false;
    }
    if (response != nullptr) {
        *response = std::move(r);
    }
    return true;
}

} // namespace mcpracktui

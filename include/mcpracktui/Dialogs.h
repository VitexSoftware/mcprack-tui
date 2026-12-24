#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/TV.h"
#include "mcpracktui/WindowColors.h"

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcpracktui {

// Dialog base with this application's fixed colors.
class AppDialog : public TDialog {
public:
    AppDialog(const TRect &bounds, const std::string &title)
        : TWindowInit(&TDialog::initFrame), TDialog(bounds, title) {
        options |= ofCentered;
    }

    TColorAttr mapColor(uchar index) override {
        TColorAttr color;
        return windowColor(index, color) ? color : TDialog::mapColor(index);
    }
};

// Runs and destroys the dialog.
ushort runDialog(TDialog *dialog);

void showError(const std::string &text);
void showInfo(const std::string &text);
// "No" is the default button.
bool confirm(const std::string &question);

void showText(const std::string &title, const std::string &body);
// Like showText(), with a button that saves `content` (mode 0600). `body` is
// what appears on the screen, so it can be a masked version.
void showSavable(const std::string &title, const std::string &body, const std::string &content,
                 const std::string &filename);

// Index into `labels`, or -1 when cancelled.
int pickIndex(const std::vector<std::string> &labels, const std::string &title, int current = -1);
// Loads every row of `path`; null when cancelled.
nlohmann::json pickRow(const ApiClient &client, const std::string &path, const std::string &title);

struct CheckItem {
    std::string label;
    bool checked = false;
};
bool runChecklist(const std::string &title, std::vector<CheckItem> &items);

// Dialog size: `wanted` cells, at most the desktop, never less than the size
// the dialog was laid out for.
int dialogWidth(int minimum, int wanted);
int dialogHeight(int minimum, int wanted);
// Cells of the widest line.
int widestLine(const std::vector<std::string> &lines);

// Text cut or padded to exactly `width` terminal cells.
std::string fit(const std::string &text, int width);

// Runs the request; shows the error and returns false when it fails.
bool callApi(const ApiClient &client, const ApiRequest &request, ApiResponse *response = nullptr);

// Lines of at most `width` columns, broken at spaces.
std::vector<std::string> wrap(const std::string &text, int width);

} // namespace mcpracktui

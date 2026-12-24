#include "mcpracktui/SyncWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/TranscriptView.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowColors.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

namespace mcpracktui {

SyncWindow::SyncWindow(const TRect &bounds, const SyncTool &tool)
    : TWindowInit(&TWindow::initFrame),
      TWindow(bounds, std::string(_("Sync")) + ": " + tool.label, wnNoNumber) {
    options |= ofTileable;
    const int w = size.x;
    const int h = size.y;
    list_ = new SimpleListViewer(TRect(1, 2, w - 1, h - 3), standardScrollBar(sbVertical | sbHandleKeyboard),
                                 standardScrollBar(sbHorizontal | sbHandleKeyboard));
    growFill(list_);
    insert(list_);
    TView *stop = new AppButton(TRect(2, h - 3, 14, h - 1), _("Stop"), cmSyncStop, bfNormal);
    stickBottom(stop);
    insert(stop);
    TView *close = new AppButton(TRect(15, h - 3, 27, h - 1), _("Close"), cmSyncClose, bfNormal);
    stickBottom(close);
    insert(close);
    list_->select();
}

std::string SyncWindow::start(const SyncTool &tool, const SyncProcess::Environment &environment) {
    const std::string error = process_.start(tool, environment);
    showOutput();
    return error;
}

void SyncWindow::showOutput() {
    // The first row of a list is its header.
    std::vector<std::string> rows{process_.truncated() ? _("(the beginning was left out)") : _("Output:")};
    std::string output = process_.output();
    while (!output.empty() && output.back() == '\n') {
        output.pop_back();
    }
    if (!output.empty()) {
        for (auto &line : wrapKeepingIndent(output, size.x - 4)) {
            rows.push_back(std::move(line));
        }
    }
    const auto count = static_cast<short>(rows.size());
    list_->setRows(std::move(rows));
    list_->focusItem(static_cast<short>(count - 1));
    drawView();
}

void SyncWindow::changeBounds(const TRect &bounds) {
    const int width = size.x;
    TWindow::changeBounds(bounds);
    if (size.x != width) {
        showOutput();
    }
}

void SyncWindow::pump() {
    if (process_.poll()) {
        showOutput();
    }
    if (done_ && !process_.running()) {
        const auto done = std::move(done_);
        done_ = nullptr;
        if (!stopped_) {
            done(process_.exitCode());
        }
    }
}

void SyncWindow::draw() {
    TWindow::draw();
    std::string text;
    const int code = process_.exitCode();
    if (process_.running()) {
        text = stopped_ ? _("Stopping...") : _("Running...");
    } else if (stopped_) {
        text = _("Stopped.");
    } else if (code == 0) {
        text = _("Done.");
    } else if (code == 2) {
        text = _("Failed: the tool is missing settings (exit code 2).");
    } else if (code == 3) {
        text = _("Refused: the server's answer is unsafe (exit code 3).");
    } else if (code >= 0) {
        text = std::string(_("Failed, exit code:")) + " " + std::to_string(code);
    }
    const bool failed = !process_.running() && code > 0;
    const TColorAttr color = failed ? TColorAttr(TColor(TColorRGB(0xFF8080)), TColor(TColorRGB(kWindowBg))) : mapColor(6);
    TDrawBuffer b;
    b.moveStr(0, fit(text, size.x - 4), color);
    writeLine(2, 1, static_cast<short>(size.x - 4), 1, b);
}

void SyncWindow::handleEvent(TEvent &event) {
    TWindow::handleEvent(event);
    if (event.what != evCommand) {
        return;
    }
    if (event.message.command == cmSyncStop) {
        clearEvent(event);
        if (process_.running()) {
            stopped_ = true;
            process_.stop();
            drawView();
        }
    } else if (event.message.command == cmSyncClose) {
        clearEvent(event);
        close();
    }
}

TColorAttr SyncWindow::mapColor(uchar index) {
    TColorAttr color;
    return windowColor(index, color) ? color : TWindow::mapColor(index);
}

} // namespace mcpracktui

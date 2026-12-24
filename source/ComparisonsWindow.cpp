#include "mcpracktui/ComparisonsWindow.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/SimpleListViewer.h"
#include "mcpracktui/TranscriptView.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

namespace mcpracktui {

namespace {

std::string seconds(long ms) {
    return ms < 0 ? std::string() : std::to_string(ms / 1000) + "." + std::to_string(ms / 100 % 10) + " s";
}

std::string firstLine(const std::string &text) { return sanitize(text.substr(0, text.find('\n'))); }

std::string wrapped(const std::string &text) {
    std::string out;
    for (const auto &line : wrapKeepingIndent(text, std::max(74, TProgram::deskTop->size.x - 6))) {
        out += line + "\n";
    }
    return out;
}

void focusRow(SimpleListViewer &list, short at) {
    if (at > 0 && at < static_cast<short>(list.rowCount())) {
        list.focusItem(at);
        list.drawView();
    }
}

void exportRecords(const std::vector<Comparison> &comparisons) {
    const int format = pickIndex({"Markdown", "CSV"}, _("Export"));
    if (format < 0) {
        return;
    }
    const std::string content = format == 0 ? exportMarkdown(comparisons) : exportCsv(comparisons);
    showSavable(_("Export"), content, content, format == 0 ? "comparison.md" : "comparison.csv");
}

void showSummary(const std::vector<Comparison> &comparisons) {
    const auto rows = summarize(comparisons);
    int longest = 29;
    for (const auto &row : rows) {
        longest = std::max(longest, static_cast<int>(strwidth(sanitize(row.subject))));
    }
    // 50 cells hold the four counts and the median.
    const int name = std::max(30, std::min(longest + 1, TProgram::deskTop->size.x - 50));
    std::string out = fit(_("Model or agent"), name) + fit(_("Tries"), 7) + fit(_("Solved"), 9) +
                      fit(_("Partly"), 9) + fit(_("Failed"), 9) + _("Median") + "\n";
    for (const auto &row : rows) {
        out += fit(sanitize(row.subject.empty() ? std::string("?") : row.subject), name) +
               fit(std::to_string(row.attempts), 7) + fit(std::to_string(row.pass), 9) +
               fit(std::to_string(row.partial), 9) + fit(std::to_string(row.fail), 9) + seconds(row.medianMs) + "\n";
        if (!row.settings.empty()) {
            out += "  " + sanitize(row.settings) + "\n";
        }
    }
    out += std::string("\n") + _("Agents run with tools, chats ask the model alone.") + "\n" +
           _("A few tries prove little: answers differ.") + "\n";
    showText(_("Summary"), out);
}

class AttemptDialog : public AppDialog {
public:
    AttemptDialog(const ComparisonStore &store, const ScreenReader &screen, const std::string &id)
        : TWindowInit(&TDialog::initFrame),
          AppDialog(TRect(0, 0, dialogWidth(78, TProgram::deskTop->size.x - 4),
                          dialogHeight(20, TProgram::deskTop->size.y - 2)), _("Attempt")),
          store_(store),
          screen_(screen),
          id_(id) {
        const int h = size.y;
        list_ = new SimpleListViewer(TRect(1, 1, size.x - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                     standardScrollBar(sbHorizontal | sbHandleKeyboard));
        insert(list_);
        const std::pair<const char *, ushort> buttons[] = {
            {_("~S~olved"), cmRatePass},   {_("~P~artly"), cmRatePartial}, {_("~F~ailed"), cmRateFail},
            {_("~E~dit"), cmRunEdit},      {_("~A~nswer"), cmRunAnswer},   {_("P~r~ompt"), cmRunPrompt},
            {_("Close"), cmCancel}};
        int x = 1;
        for (const auto &b : buttons) {
            insert(new AppButton(TRect(x, h - 3, x + 11, h - 1), b.first, b.second, bfNormal));
            x += 11;
        }
        reload();
        list_->select();
    }

    void handleEvent(TEvent &event) override {
        const bool activated = event.what == evBroadcast && event.message.command == cmListItemSelected &&
                               event.message.infoPtr == list_;
        TDialog::handleEvent(event);
        if (activated) {
            clearEvent(event);
            answer();
            return;
        }
        if (event.what != evCommand) {
            return;
        }
        switch (event.message.command) {
        case cmRatePass:
            rate(kVerdictPass);
            break;
        case cmRatePartial:
            rate(kVerdictPartial);
            break;
        case cmRateFail:
            rate(kVerdictFail);
            break;
        case cmRunEdit:
            edit();
            break;
        case cmRunAnswer:
            answer();
            break;
        case cmRunPrompt:
            showSavable(_("Prompt"), wrapped(comparison_.prompt), comparison_.prompt, "prompt.txt");
            break;
        default:
            return;
        }
        clearEvent(event);
    }

private:
    int selected() const {
        const int at = list_->focused - 1; // row 0 is the header
        return at >= 0 && at < static_cast<int>(comparison_.runs.size()) ? at : -1;
    }

    void reload() {
        const short at = list_->focused;
        store_.load(id_, comparison_);
        std::vector<std::string> rows{fit(_("Rating"), 17) + fit(_("State"), 12) + fit(_("Time"), 9) + _("Window")};
        for (const auto &r : comparison_.runs) {
            std::string state = statusName(r.status);
            if (!r.error.empty()) {
                state = _("error");
            }
            std::string row = fit(verdictName(r.verdict), 17) + fit(state, 12) + fit(seconds(r.totalMs), 9) +
                              sanitize(r.label);
            const std::string extra = !r.note.empty() ? r.note : !r.error.empty() ? r.error : r.skipReason;
            if (!extra.empty()) {
                row += " - " + firstLine(extra);
            }
            rows.push_back(row);
        }
        list_->setRows(std::move(rows));
        focusRow(*list_, at);
    }

    // The agent's screen belongs to this attempt only while no newer prompt
    // has gone to the same window.
    std::string currentScreen(const ComparisonRun &run) const {
        if (run.agent.empty() || run.serial.empty()) {
            return {};
        }
        for (const auto &c : store_.list()) {
            if (c.id == id_) {
                break; // newest first: the rest are older
            }
            for (const auto &other : c.runs) {
                if (other.serial == run.serial && other.status == "sent") {
                    return {};
                }
            }
        }
        return screen_(run.serial);
    }

    void change(const std::function<void(ComparisonRun &)> &apply) {
        const int at = selected();
        if (at < 0) {
            return;
        }
        const std::string error = store_.update(id_, static_cast<std::size_t>(at), apply);
        if (!error.empty()) {
            showError(error);
        }
        reload();
    }

    void rate(const std::string &verdict) {
        const int at = selected();
        if (at < 0) {
            return;
        }
        const ComparisonRun &run = comparison_.runs[static_cast<std::size_t>(at)];
        if (run.status == "skipped") {
            showInfo(_("The prompt did not reach this window."));
            return;
        }
        const std::string screen = currentScreen(run);
        change([&](ComparisonRun &r) {
            r.verdict = r.verdict == verdict ? "" : verdict; // again = take back
            if (!screen.empty()) {
                r.screen = screen;
            }
        });
    }

    void edit() {
        const int at = selected();
        if (at < 0) {
            return;
        }
        ComparisonRun run = comparison_.runs[static_cast<std::size_t>(at)];
        // An agent keeps its model: offer what was written for it before.
        if (!run.agent.empty()) {
            for (const auto &c : store_.list()) {
                for (const auto &other : c.runs) {
                    if (other.serial == run.serial) {
                        run.model = run.model.empty() ? other.model : run.model;
                        run.settings = run.settings.empty() ? other.settings : run.settings;
                    }
                }
            }
        }
        FormSpec spec;
        spec.title = trim(fit(sanitize(run.label), 40));
        spec.create = false;
        const auto field = [](const char *key, const std::string &label, const std::string &value,
                              const std::string &help) {
            return FieldDef{key, label, FieldType::Text, value, false, false, help, {}, ""};
        };
        spec.fields = {field("model", _("Model"), run.model, _("For an agent: the model it was set to.")),
                       field("settings", _("Settings"), run.settings, _("What could change the result.")),
                       field("note", _("Note"), run.note, "")};
        spec.create = true; // prefill from `initial`, not from a row
        FieldValues after;
        if (runForm(spec, [&after](const nlohmann::json &, const FieldValues &values) {
                after = values;
                return true;
            })) {
            change([&after](ComparisonRun &r) {
                r.model = after["model"];
                r.settings = after["settings"];
                r.note = after["note"];
            });
        }
    }

    void answer() {
        const int at = selected();
        if (at < 0) {
            return;
        }
        const ComparisonRun &run = comparison_.runs[static_cast<std::size_t>(at)];
        std::string text = run.answer;
        if (!run.agent.empty()) {
            const std::string screen = currentScreen(run);
            text = screen.empty() ? run.screen : screen;
        }
        if (text.empty()) {
            showInfo(run.error.empty() ? std::string(_("There is no answer yet.")) : run.error);
            return;
        }
        showSavable(sanitize(run.label), wrapped(text), text, "answer.txt");
    }

    const ComparisonStore &store_;
    const ScreenReader &screen_;
    std::string id_;
    Comparison comparison_;
    SimpleListViewer *list_ = nullptr;
};

class ComparisonsDialog : public AppDialog {
public:
    ComparisonsDialog(const ComparisonStore &store, const ScreenReader &screen)
        : TWindowInit(&TDialog::initFrame),
          AppDialog(TRect(0, 0, dialogWidth(76, TProgram::deskTop->size.x - 4),
                          dialogHeight(20, TProgram::deskTop->size.y - 2)), _("Results")),
          store_(store),
          screen_(screen) {
        const int w = size.x;
        const int h = size.y;
        list_ = new SimpleListViewer(TRect(1, 1, w - 1, h - 4), standardScrollBar(sbVertical | sbHandleKeyboard),
                                     standardScrollBar(sbHorizontal | sbHandleKeyboard));
        insert(list_);
        insert(new AppButton(TRect(2, h - 3, 14, h - 1), _("~O~pen"), cmRunOpen, bfDefault));
        insert(new AppButton(TRect(15, h - 3, 28, h - 1), _("S~u~mmary"), cmRunSummary, bfNormal));
        insert(new AppButton(TRect(29, h - 3, 41, h - 1), _("E~x~port"), cmRunExport, bfNormal));
        insert(new AppButton(TRect(42, h - 3, 54, h - 1), _("~D~elete"), cmChatDelete, bfNormal));
        insert(new AppButton(TRect(w - 14, h - 3, w - 2, h - 1), _("Close"), cmCancel, bfNormal));
        reload();
        list_->select();
    }

    void handleEvent(TEvent &event) override {
        if (event.what == evKeyDown && event.keyDown.keyCode == kbDel) {
            remove();
            clearEvent(event);
            return;
        }
        const bool activated = event.what == evBroadcast && event.message.command == cmListItemSelected &&
                               event.message.infoPtr == list_;
        TDialog::handleEvent(event);
        if (activated) {
            clearEvent(event);
            open();
            return;
        }
        if (event.what != evCommand) {
            return;
        }
        switch (event.message.command) {
        case cmRunOpen:
            open();
            break;
        case cmRunSummary:
            showSummary(records_);
            break;
        case cmRunExport:
            exportRecords(records_);
            break;
        case cmChatDelete:
            remove();
            break;
        default:
            return;
        }
        clearEvent(event);
    }

private:
    const Comparison *selected() const {
        const int at = list_->focused - 1;
        return at >= 0 && at < static_cast<int>(records_.size()) ? &records_[static_cast<std::size_t>(at)] : nullptr;
    }

    void reload() {
        const short at = list_->focused;
        records_ = store_.list();
        std::vector<std::string> rows{fit(_("Sent"), 18) + fit(_("Rated"), 11) + _("Prompt")};
        for (const auto &c : records_) {
            int rated = 0;
            int sent = 0;
            for (const auto &r : c.runs) {
                sent += r.status != "skipped" ? 1 : 0;
                rated += r.verdict.empty() ? 0 : 1;
            }
            rows.push_back(fit(localTime(c.created), 18) +
                           fit(std::to_string(rated) + "/" + std::to_string(sent), 11) + firstLine(c.prompt));
        }
        if (records_.empty()) {
            rows.push_back(_("(empty)"));
        }
        list_->setRows(std::move(rows));
        focusRow(*list_, at);
    }

    void open() {
        const Comparison *c = selected();
        if (c != nullptr) {
            runDialog(new AttemptDialog(store_, screen_, c->id));
            reload();
        }
    }

    void remove() {
        const Comparison *c = selected();
        if (c == nullptr || !confirm(std::string(_("Delete the record?")) + "\n" + fit(firstLine(c->prompt), 40))) {
            return;
        }
        const std::string error = store_.remove(c->id);
        if (!error.empty()) {
            showError(error);
        }
        reload();
    }

    const ComparisonStore &store_;
    const ScreenReader &screen_;
    std::vector<Comparison> records_;
    SimpleListViewer *list_ = nullptr;
};

} // namespace

void showComparisons(const ComparisonStore &store, const ScreenReader &screen) {
    runDialog(new ComparisonsDialog(store, screen));
}

} // namespace mcpracktui

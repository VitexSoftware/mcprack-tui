#include "mcpracktui/BenchmarkWizard.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/CheckList.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <array>

namespace mcpracktui {

namespace {

constexpr unsigned short cmWizardNext = 1270;
constexpr unsigned short cmWizardBack = 1271;
constexpr unsigned short cmWizardStep = 1272;    // a finished step was clicked
constexpr unsigned short cmWizardChanged = 1273; // a choice changed

enum Step { kModels, kTasks, kRepeat, kNote, kSteps };
constexpr std::array<int, 3> kRepeats = {1, 3, 5};

// Text that can change while the dialog is open.
class Text : public TView {
public:
    Text(const TRect &bounds, uint32_t color) : TView(bounds), color_(color) {}

    void set(const std::string &text) {
        text_ = text;
        drawView();
    }

    void draw() override {
        const TColorAttr attr{TColor(TColorRGB(color_)), TColor(TColorRGB(kWindowBg))};
        const std::vector<std::string> lines = wrap(text_, size.x);
        for (int y = 0; y < size.y; ++y) {
            TDrawBuffer b;
            b.moveChar(0, ' ', attr, size.x);
            if (y < static_cast<int>(lines.size())) {
                b.moveStr(0, lines[static_cast<std::size_t>(y)], attr);
            }
            writeLine(0, static_cast<short>(y), size.x, 1, b);
        }
    }

private:
    uint32_t color_;
    std::string text_;
};

// The breadcrumb of all steps: done ones are ticked and can be clicked.
class Stepper : public TView {
public:
    Stepper(const TRect &bounds, std::vector<std::string> names) : TView(bounds), names_(std::move(names)) {}

    int current = 0;
    int clicked = 0;

    void draw() override {
        TDrawBuffer b;
        const TColor bg{TColorRGB(kWindowBg)};
        b.moveChar(0, ' ', TColorAttr(TColor(TColorRGB(0x8FA0B8)), bg), size.x);
        ends_.clear();
        int x = 0;
        for (int i = 0; i < static_cast<int>(names_.size()); ++i) {
            if (i > 0) {
                x += b.moveStr(static_cast<ushort>(x), " ── ", TColorAttr(TColor(TColorRGB(0x6B7C93)), bg));
            }
            const std::string label = (i < current ? std::string(" ✓ ") : " " + std::to_string(i + 1) + " ") +
                                      names_[static_cast<std::size_t>(i)] + " ";
            const TColorAttr color = i == current
                                         ? TColorAttr(TColor(TColorRGB(0xFFFFFF)), TColor(TColorRGB(0x264F78)))
                                         : TColorAttr(TColor(TColorRGB(i < current ? 0x7FD18B : 0x8FA0B8)), bg);
            x += b.moveStr(static_cast<ushort>(x), label, color);
            ends_.push_back(x);
        }
        writeLine(0, 0, size.x, 1, b);
    }

    void handleEvent(TEvent &event) override {
        TView::handleEvent(event);
        if (event.what != evMouseDown) {
            return;
        }
        const int x = makeLocal(event.mouse.where).x;
        for (int i = 0; i < static_cast<int>(ends_.size()) && i < current; ++i) {
            if (x < ends_[static_cast<std::size_t>(i)]) {
                clicked = i;
                message(owner, evBroadcast, cmWizardStep, this);
                break;
            }
        }
        clearEvent(event);
    }

private:
    std::vector<std::string> names_;
    std::vector<int> ends_; // column behind each step
};

class RepeatButtons : public TRadioButtons {
public:
    using TRadioButtons::TRadioButtons;

    void press(int item) override {
        TRadioButtons::press(item);
        message(owner, evBroadcast, cmWizardChanged, this);
    }
    void movedTo(int item) override {
        TRadioButtons::movedTo(item);
        message(owner, evBroadcast, cmWizardChanged, this);
    }
    int chosen() const { return std::min(static_cast<int>(value), static_cast<int>(kRepeats.size()) - 1); }
    void choose(int item) {
        value = static_cast<uint32_t>(item);
        sel = item;
    }
};

class Wizard : public AppDialog {
public:
    Wizard(const TRect &bounds, const std::vector<std::string> &models, const std::vector<std::string> &tasks,
           BenchmarkChoice &choice)
        : TWindowInit(&TDialog::initFrame), AppDialog(bounds, _("Model benchmark")), choice_(choice),
          modelNames_(models), taskNames_(tasks) {
        const int w = size.x;
        const int h = size.y;
        stepper_ = add(new Stepper(TRect(3, 1, w - 3, 2),
                                   {_("Models"), _("Tasks"), _("Repetitions"), _("Note")}));
        heading_ = add(new Text(TRect(3, 3, w - 3, 5), 0xF2C23E));

        models_ = addList(models);
        tasks_ = addList(tasks);

        repeat_ = add(new RepeatButtons(
            TRect(3, 6, w - 3, 9),
            new TSItem((std::string("1× – ") + _("quick check")).c_str(),
                       new TSItem((std::string("3× – ") + _("recommended")).c_str(),
                                  new TSItem((std::string("5× – ") + _("thorough")).c_str(), nullptr)))));
        repeat_->choose(1);

        note_ = add(new tvw::LineEdit(TRect(3, 6, w - 3, 7), 1023));
        std::vector<char> data(1024, '\0');
        choice.note.copy(data.data(), data.size() - 1);
        note_->setData(data.data());

        summary_ = add(new Text(TRect(3, 8, w - 3, h - 5), 0xF0F0F0));
        status_ = add(new Text(TRect(3, h - 5, w - 3, h - 4), 0x8FA0B8));
        error_ = add(new Text(TRect(3, h - 4, w - 3, h - 3), 0xFF8080));

        add(new AppButton(TRect(2, h - 3, 16, h - 1), _("Cancel"), cmCancel, bfNormal));
        back_ = add(new AppButton(TRect(w - 36, h - 3, w - 20, h - 1), _("‹ ~B~ack"), cmWizardBack, bfNormal));
        next_ = add(new AppButton(TRect(w - 19, h - 3, w - 3, h - 1), _("~N~ext ›"), cmWizardNext, bfDefault));
        show(kModels);
    }

    void handleEvent(TEvent &event) override {
        if (event.what == evBroadcast && event.message.command == cmWizardStep) {
            show(stepper_->clicked);
            clearEvent(event);
            return;
        }
        if (event.what == evBroadcast && event.message.command == cmWizardChanged) {
            update();
            clearEvent(event);
            return;
        }
        TDialog::handleEvent(event);
        if (event.what != evCommand) {
            return;
        }
        if (event.message.command == cmWizardBack && step_ > 0) {
            show(step_ - 1);
            clearEvent(event);
        } else if (event.message.command == cmWizardNext) {
            next();
            clearEvent(event);
        }
    }

private:
    template <class View> View *add(View *view) {
        insert(view);
        return view;
    }

    CheckList *addList(const std::vector<std::string> &names) {
        const int w = size.x;
        const int h = size.y;
        auto *bar = add(new TScrollBar(TRect(w - 3, 6, w - 2, h - 5)));
        auto *list = add(new CheckList(TRect(2, 5, w - 3, h - 5), _("Select all"), bar));
        std::vector<std::pair<int, std::string>> items;
        for (std::size_t i = 0; i < names.size(); ++i) {
            items.emplace_back(static_cast<int>(i), sanitize(names[i]));
        }
        list->setItems(std::move(items));
        list->onChange = [this] { update(); };
        return list;
    }

    static void visible(TView *view, bool yes) {
        if (yes) {
            view->show();
        } else {
            view->hide();
        }
    }

    void show(int step) {
        step_ = step;
        stepper_->current = step;
        stepper_->drawView();
        const char *headings[kSteps] = {_("Choose the models to test."), _("Choose the tasks every model gets."),
                                        _("How many times should every task run? More runs give steadier results "
                                          "but take longer."),
                                        _("Hardware and settings")};
        heading_->set(headings[step]);
        error_->set("");
        models_->showList(step == kModels);
        tasks_->showList(step == kTasks);
        visible(repeat_, step == kRepeat);
        visible(note_, step == kNote);
        visible(summary_, step == kNote);
        visible(back_, step > 0);

        delete[] const_cast<char *>(next_->title);
        next_->title = newStr(step == kNote ? _("~S~tart test") : _("~N~ext ›"));
        next_->drawView();

        TView *first[kSteps] = {models_, tasks_, repeat_, note_};
        first[step]->select();
        update();
    }

    // The live line under the page, as a web form keeps its totals.
    void update() {
        if (status_ == nullptr) {
            return; // still being built
        }
        const std::size_t models = models_->checkedIds().size();
        const std::size_t tasks = tasks_->checkedIds().size();
        const int repeat = kRepeats[static_cast<std::size_t>(repeat_->chosen())];
        const std::string requests = std::string(_("Requests to send:")) + " " +
                                     std::to_string(models * tasks * static_cast<std::size_t>(repeat));
        const auto selected = [](std::size_t n, std::size_t all) {
            return std::string(_("Selected:")) + " " + std::to_string(n) + " / " + std::to_string(all);
        };
        if (step_ == kModels) {
            status_->set(selected(models, modelNames_.size()));
        } else if (step_ == kTasks) {
            status_->set(selected(tasks, taskNames_.size()));
        } else {
            status_->set(requests);
        }
        if ((step_ == kModels && models > 0) || (step_ == kTasks && tasks > 0)) {
            error_->set("");
        }
        summary_->set(std::string(_("A note stored with the run, so that later runs can be compared.")) + "\n\n" +
                      _("Models") + ": " + std::to_string(models) + "\n" + _("Tasks") + ": " +
                      std::to_string(tasks) + "\n" + _("Repetitions") + ": " + std::to_string(repeat) + "×");
    }

    void next() {
        if (step_ == kModels && models_->checkedIds().empty()) {
            error_->set(_("Choose at least one model."));
            return;
        }
        if (step_ == kTasks && tasks_->checkedIds().empty()) {
            error_->set(_("Choose at least one task."));
            return;
        }
        if (step_ < kNote) {
            show(step_ + 1);
            return;
        }
        choice_.models = models_->checkedIds();
        choice_.tasks = tasks_->checkedIds();
        choice_.repeat = kRepeats[static_cast<std::size_t>(repeat_->chosen())];
        std::vector<char> data(1024, '\0');
        note_->getData(data.data());
        choice_.note = data.data();
        endModal(cmOK);
    }

    BenchmarkChoice &choice_;
    const std::vector<std::string> &modelNames_;
    const std::vector<std::string> &taskNames_;
    int step_ = 0;
    Stepper *stepper_ = nullptr;
    Text *heading_ = nullptr;
    Text *summary_ = nullptr;
    Text *status_ = nullptr;
    Text *error_ = nullptr;
    CheckList *models_ = nullptr;
    CheckList *tasks_ = nullptr;
    RepeatButtons *repeat_ = nullptr;
    tvw::LineEdit *note_ = nullptr;
    AppButton *back_ = nullptr;
    AppButton *next_ = nullptr;
};

} // namespace

bool runBenchmarkWizard(const std::vector<std::string> &models, const std::vector<std::string> &tasks,
                        BenchmarkChoice &choice) {
    const int rows = static_cast<int>(std::max(models.size(), tasks.size()));
    const TRect bounds(0, 0, dialogWidth(76, 84), dialogHeight(20, std::min(rows + 11, 30)));
    return runDialog(new Wizard(bounds, models, tasks, choice)) == cmOK;
}

} // namespace mcpracktui

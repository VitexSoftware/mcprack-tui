#include "mcpracktui/TV.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/AppButton.h"
#include "mcpracktui/Commands.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/WindowLayout.h"
#include "mcpracktui/i18n.h"

#include <algorithm>

namespace mcpracktui {

namespace {

constexpr std::size_t kFieldsPerPage = 12;
constexpr int kLabelWidth = 28;

class FormDialog : public AppDialog {
public:
    FormDialog(const FormSpec &spec, const FormSubmit &submit)
        : TWindowInit(&TDialog::initFrame), AppDialog(TRect(0, 0, dialogWidth(76, std::min(120, TProgram::deskTop->size.x - 4)), height(spec)), spec.title), spec_(spec), submit_(submit) {
        before_ = initialValues(spec_.fields, spec_.create, spec_.row);
        values_ = before_;
        const int h = size.y;
        insert(new AppButton(TRect(2, h - 3, 16, h - 1), spec.saves ? _("~S~ave") : _("~O~K"), cmFormOk, bfDefault));
        if (spec_.fields.size() > kFieldsPerPage) {
            insert(new AppButton(TRect(18, h - 3, 32, h - 1), _("~P~revious"), cmFormPrevPage, bfNormal));
            insert(new AppButton(TRect(34, h - 3, 48, h - 1), _("Ne~x~t"), cmFormNextPage, bfNormal));
        }
        insert(new AppButton(TRect(size.x - 16, h - 3, size.x - 2, h - 1), _("Cancel"), cmCancel, bfNormal));
        showPage(0);
    }

    void draw() override {
        AppDialog::draw();
        const FieldDef *f = focusedField();
        std::string text;
        if (f != nullptr) {
            text = f->help;
            if (!f->choices.empty()) {
                text += (text.empty() ? "" : "  ") + std::string(_("F2: choices"));
            }
            if (tooLong(f->key)) {
                text = _("Too long to be edited here; it stays unchanged.");
            }
        }
        TDrawBuffer b;
        const TColorAttr color(TColor(TColorRGB(0x8FA0B8)), TColor(TColorRGB(kWindowBg)));
        const std::vector<std::string> lines = wrap(sanitize(text), size.x - 4);
        for (int i = 0; i < 2; ++i) {
            const std::string line = static_cast<std::size_t>(i) < lines.size() ? lines[i] : std::string();
            b.moveStr(0, fit(line, size.x - 4), color);
            writeLine(2, static_cast<short>(size.y - 5 + i), static_cast<short>(size.x - 4), 1, b);
        }
    }

    void handleEvent(TEvent &event) override {
        if (event.what == evKeyDown && event.keyDown.keyCode == kbF2) {
            choose();
            clearEvent(event);
            return;
        }
        const TView *was = current;
        TDialog::handleEvent(event);
        if (current != was) {
            drawView(); // the help line follows the focus
        }
        if (event.what != evCommand) {
            return;
        }
        switch (event.message.command) {
        case cmFormOk:
            clearEvent(event);
            submit();
            break;
        case cmFormNextPage:
            clearEvent(event);
            if ((page_ + 1) * kFieldsPerPage < spec_.fields.size()) {
                showPage(page_ + 1);
            }
            break;
        case cmFormPrevPage:
            clearEvent(event);
            if (page_ > 0) {
                showPage(page_ - 1);
            }
            break;
        default:
            break;
        }
    }

private:
    // One value out of the choices, or any other; a list collects more (F2).
    static bool hasDropDown(const FieldDef &f) {
        return !f.choices.empty() && f.type == FieldType::Text && !f.secret;
    }

    static int height(const FormSpec &spec) {
        return static_cast<int>(std::min(spec.fields.size(), kFieldsPerPage)) + 8;
    }

    bool tooLong(const std::string &key) const {
        const auto it = before_.find(key);
        return it != before_.end() && it->second.size() > kMaxFieldLength;
    }

    const FieldDef *focusedField() const {
        for (std::size_t i = 0; i < inputs_.size(); ++i) {
            if (inputs_[i] == current) {
                return &spec_.fields[page_ * kFieldsPerPage + i];
            }
        }
        return nullptr;
    }

    void readPage() {
        for (std::size_t i = 0; i < inputs_.size(); ++i) {
            const FieldDef &f = spec_.fields[page_ * kFieldsPerPage + i];
            if (f.type == FieldType::Bool) {
                values_[f.key] = static_cast<tvw::CheckBox *>(inputs_[i])->isChecked() ? "true" : "false";
            } else if (!tooLong(f.key)) {
                values_[f.key] = static_cast<TInputLine *>(inputs_[i])->data;
            }
        }
    }

    void showPage(std::size_t page) {
        readPage();
        for (TView *v : pageViews_) {
            remove(v);
            TObject::destroy(v);
        }
        pageViews_.clear();
        inputs_.clear();
        page_ = page;

        int y = 2;
        const std::size_t begin = page_ * kFieldsPerPage;
        const std::size_t end = std::min(begin + kFieldsPerPage, spec_.fields.size());
        for (std::size_t i = begin; i < end; ++i, ++y) {
            const FieldDef &f = spec_.fields[i];
            const int x = kLabelWidth + 3;
            TView *input = nullptr;
            if (f.type == FieldType::Bool) {
                auto *box = new tvw::CheckBox(TRect(x, y, x + 8, y + 1), "");
                box->setChecked(values_[f.key] == "true");
                input = box;
            } else {
                const TRect r(x, y, size.x - 2, y + 1);
                const std::string text = values_[f.key].substr(0, kMaxFieldLength);
                const int limit = static_cast<int>(kMaxFieldLength);
                if (hasDropDown(f)) {
                    auto *combo = new tvw::EditableComboBox(r, limit);
                    std::vector<tvw::Item> items;
                    for (const auto &choice : f.choices) {
                        items.emplace_back(choice, choice);
                    }
                    combo->setItems(std::move(items));
                    combo->setText(text);
                    input = combo;
                } else {
                    tvw::LineEdit *line = nullptr;
                    if (f.secret) {
                        auto *password = new tvw::PasswordLine(r, limit);
                        password->revealable = false;
                        line = password;
                    } else {
                        line = new tvw::LineEdit(r, limit);
                    }
                    line->setText(text);
                    input = line;
                }
            }
            auto *label = new TLabel(TRect(1, y, kLabelWidth + 2, y + 1),
                                     fit(f.label + (f.required ? " *" : ""), kLabelWidth), input);
            insert(label);
            insert(input);
            pageViews_.push_back(label);
            pageViews_.push_back(input);
            inputs_.push_back(input);
        }
        if (!inputs_.empty()) {
            inputs_.front()->select();
        }
        drawView();
    }

    void choose() {
        const FieldDef *f = focusedField();
        if (f == nullptr || f->choices.empty()) {
            return;
        }
        const auto at = static_cast<std::size_t>(f - spec_.fields.data()) - page_ * kFieldsPerPage;
        if (hasDropDown(*f)) {
            static_cast<tvw::EditableComboBox *>(inputs_[at])->open();
            return;
        }
        readPage();
        const int i = pickIndex(f->choices, f->label);
        if (i < 0) {
            return;
        }
        const std::string &choice = f->choices[static_cast<std::size_t>(i)];
        std::string &value = values_[f->key];
        // A list collects the choices, anything else is replaced.
        value = f->type == FieldType::List && !trim(value).empty() ? value + ", " + choice : choice;
        static_cast<tvw::LineEdit *>(inputs_[at])->setText(value.substr(0, kMaxFieldLength));
    }

    void submit() {
        readPage();
        nlohmann::json body;
        const std::string error = buildBody(spec_.fields, before_, values_, spec_.create, body);
        if (!error.empty()) {
            showError(error);
            return;
        }
        if (submit_(body, values_)) {
            endModal(cmOK);
        }
    }

    FormSpec spec_;
    FormSubmit submit_;
    FieldValues before_;
    FieldValues values_;
    std::vector<TView *> pageViews_;
    std::vector<TView *> inputs_;
    std::size_t page_ = 0;
};

} // namespace

bool runForm(const FormSpec &spec, const FormSubmit &submit) {
    return runDialog(new FormDialog(spec, submit)) == cmOK;
}

bool promptText(const std::string &title, const std::string &label, std::string &value, const std::string &help,
                const std::vector<std::string> &choices) {
    FormSpec spec;
    spec.title = title;
    spec.fields = {{"value", label, FieldType::Text, value, false, false, help, choices, ""}};
    return runForm(spec, [&](const nlohmann::json &, const FieldValues &values) {
        value = values.at("value");
        return true;
    });
}

} // namespace mcpracktui

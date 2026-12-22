#pragma once

#include "mcpracktui/Fields.h"

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcpracktui {

struct FormSpec {
    std::string title;
    std::vector<FieldDef> fields;
    bool create = true;
    nlohmann::json row; // current values when editing
    bool saves = true;  // false: the values only choose something, so "OK"
};

// `body` as made by buildBody(), `values` is the raw text of every field.
// Return false to keep the form open (after telling the user why).
using FormSubmit = std::function<bool(const nlohmann::json &body, const FieldValues &values)>;

// True when submitted successfully.
bool runForm(const FormSpec &spec, const FormSubmit &submit);

bool promptText(const std::string &title, const std::string &label, std::string &value,
                const std::string &help = "", const std::vector<std::string> &choices = {});

} // namespace mcpracktui

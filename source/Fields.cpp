#include "mcpracktui/Fields.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

namespace mcpracktui {

std::string fieldToText(const FieldDef &field, const nlohmann::json &row) {
    if (field.secret) {
        return {};
    }
    const auto value = jsonAt(row, field.source.empty() ? field.key : field.source);
    if (field.type == FieldType::Bool) {
        return value.is_boolean() && value.get<bool>() ? "true" : "false";
    }
    if (field.type == FieldType::List && value.is_array()) {
        std::string out;
        for (const auto &item : value) {
            out += (out.empty() ? "" : ", ") + jsonToString(item);
        }
        return out;
    }
    return jsonToString(value);
}

FieldValues initialValues(const std::vector<FieldDef> &fields, bool create, const nlohmann::json &row) {
    FieldValues values;
    for (const auto &f : fields) {
        values[f.key] = create ? f.initial : fieldToText(f, row);
    }
    return values;
}

namespace {

nlohmann::json convert(const FieldDef &field, const std::string &text) {
    switch (field.type) {
    case FieldType::Bool:
        return text == "true";
    case FieldType::Int: {
        if (text.empty()) {
            return nullptr;
        }
        std::size_t used = 0;
        const long long n = std::stoll(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument(text);
        }
        return n;
    }
    case FieldType::Float: {
        if (text.empty()) {
            return nullptr;
        }
        // Independent of the locale: Czech strtod() would expect a comma.
        std::istringstream in(text);
        in.imbue(std::locale::classic());
        double n = 0;
        in >> n;
        if (in.fail() || in.peek() != std::istringstream::traits_type::eof() || !std::isfinite(n)) {
            throw std::invalid_argument(text);
        }
        return n;
    }
    case FieldType::Json:
        return text.empty() ? nlohmann::json() : nlohmann::json::parse(text);
    case FieldType::List: {
        nlohmann::json list = nlohmann::json::array();
        std::istringstream in(text);
        std::string item;
        while (std::getline(in, item, ',')) {
            if (!trim(item).empty()) {
                list.push_back(trim(item));
            }
        }
        return list;
    }
    case FieldType::Text:
        break;
    }
    return text;
}

} // namespace

std::string buildBody(const std::vector<FieldDef> &fields, const FieldValues &before, const FieldValues &after,
                      bool create, nlohmann::json &body) {
    body = nlohmann::json::object();
    for (const auto &f : fields) {
        const auto now = after.find(f.key);
        const std::string value = now == after.end() ? std::string() : now->second;
        const std::string text = f.type == FieldType::Text ? value : trim(value);
        if (f.required && trim(value).empty()) {
            return f.label + ": " + _("a value is required");
        }
        const auto was = before.find(f.key);
        const bool changed = was == before.end() || was->second != value;
        if (create ? (text.empty() && f.type != FieldType::Bool) : !changed) {
            continue;
        }
        try {
            body[f.key] = convert(f, text);
        } catch (const std::exception &) {
            return f.label + ": " + _("invalid value");
        }
    }
    return {};
}

} // namespace mcpracktui

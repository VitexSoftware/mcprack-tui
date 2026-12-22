#pragma once

#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcpracktui {

enum class FieldType { Text, Bool, Int, Float, Json, List };

struct FieldDef {
    std::string key; // member of the request body
    std::string label;
    FieldType type = FieldType::Text;
    std::string initial;    // value offered in a "new" form
    bool required = false;
    bool secret = false;    // drawn as asterisks, never prefilled
    std::string help;       // shown while the field is focused
    std::vector<std::string> choices; // F2 offers these
    std::string source;     // where the current value is in the row (default: key)
};

using FieldValues = std::map<std::string, std::string>;

// Longest value a form edits; a longer one is shown but cannot be changed.
constexpr std::size_t kMaxFieldLength = 4000;

std::string fieldToText(const FieldDef &field, const nlohmann::json &row);
// Text of every field when the form opens.
FieldValues initialValues(const std::vector<FieldDef> &fields, bool create, const nlohmann::json &row);

// JSON body for the API. Creating leaves out empty optional fields; editing
// sends only what the user changed, so nothing else can be overwritten.
// Returns an error text for the user, empty on success.
std::string buildBody(const std::vector<FieldDef> &fields, const FieldValues &before, const FieldValues &after,
                      bool create, nlohmann::json &body);

} // namespace mcpracktui

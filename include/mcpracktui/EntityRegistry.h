#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Fields.h"

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcpracktui {

struct ColumnDef {
    std::string key; // object key or JSON pointer
    std::string title;
    int width = 12;
};

struct EntityAction {
    std::string label;
    char hotkey = 0;
    // Returns true when the list should be refreshed.
    std::function<bool(ApiClient &client, const nlohmann::json &row)> run;
};

// A query parameter the user cycles through with a key.
struct ListSwitch {
    std::string label;
    char hotkey = 0;
    std::string parameter;
    std::vector<std::string> values; // the first one is the default
};

struct EntityDef {
    std::string id;
    std::string name;
    std::string listPath;
    bool paginated = false;
    std::vector<ColumnDef> columns;
    std::string rowName = "{name}"; // for questions, "{key}" placeholders

    // Path templates ("{id}" comes from the row); empty = not available.
    std::string getPath;
    std::string createPath;
    std::string updatePath;
    std::string updateMethod = "PUT";
    std::string deletePath;

    std::string deleteQuestion; // default: "Delete ...?"
    std::vector<FieldDef> createFields;
    std::vector<FieldDef> editFields;
    std::vector<ListSwitch> switches;
    std::vector<EntityAction> actions;
    // The rows are models one can chat with; "id" names them.
    bool chat = false;
    // Called after a successful create.
    std::function<void(const nlohmann::json &created)> onCreated;
};

// Rebuilt when the language changes. Views keep their own copy.
void registerEntities();
const EntityDef *findEntity(const std::string &id);

// Widths of the columns in a list `width` cells wide showing `rows`.
std::vector<int> columnWidths(const EntityDef &def, const std::vector<nlohmann::json> &rows, int width);
std::string formatHeader(const EntityDef &def, const std::vector<int> &widths);
std::string formatRow(const EntityDef &def, const nlohmann::json &row, const std::vector<int> &widths);
// `text` with "{key}" replaced from the row, cleaned for the terminal.
std::string describeRow(const std::string &text, const nlohmann::json &row);

// Shared by the list and the detail. Return true when something changed.
bool createEntity(ApiClient &client, const EntityDef &def);
bool editEntity(ApiClient &client, const EntityDef &def, nlohmann::json row);
bool deleteEntity(ApiClient &client, const EntityDef &def, const nlohmann::json &row);
bool chooseAction(ApiClient &client, const EntityDef &def, const nlohmann::json &row);

} // namespace mcpracktui

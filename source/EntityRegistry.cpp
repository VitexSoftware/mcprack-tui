#include "mcpracktui/EntityRegistry.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/Operations.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

namespace mcpracktui {

using nlohmann::json;

namespace {

std::vector<EntityDef> g_entities;

FieldDef field(const char *key, const char *label, FieldType type = FieldType::Text, const char *help = "") {
    FieldDef f;
    f.key = key;
    f.label = label;
    f.type = type;
    f.help = help;
    return f;
}

FieldDef required(FieldDef f) {
    f.required = true;
    return f;
}

FieldDef secret(FieldDef f) {
    f.secret = true;
    return f;
}

FieldDef initial(FieldDef f, const char *value) {
    f.initial = value;
    return f;
}

FieldDef choices(FieldDef f, std::vector<std::string> values) {
    f.choices = std::move(values);
    return f;
}

FieldDef from(FieldDef f, const char *source) {
    f.source = source;
    return f;
}

// An action that is one request; `question` empty = do not ask.
EntityAction requestAction(const char *label, char hotkey, const char *method, const char *path,
                           const std::string &question = "") {
    return {label, hotkey, [=](ApiClient &client, const json &row) {
                if (!question.empty() && !confirm(describeRow(question, row))) {
                    return false;
                }
                return callApi(client, {method, expandPath(path, row), nullptr, false});
            }};
}

// Subscribe / unsubscribe, depending on the current state.
EntityAction toggleSelection(const char *path) {
    return {_("Subscribe / unsubscribe"), 's', [=](ApiClient &client, const json &row) {
                return callApi(client, {jsonToBool(row, "selected") ? "DELETE" : "POST", expandPath(path, row),
                                        nullptr, false});
            }};
}

void addConfigurationActions(EntityDef &e) {
    e.actions.push_back({_("Configure..."), 'o', [](ApiClient &client, const json &row) {
                             return configureServer(client, row, expandPath("/me/overrides/{id}", row));
                         }});
    e.actions.push_back({_("Reset configuration to defaults"), 'x', [](ApiClient &client, const json &row) {
                             return resetServerConfiguration(client, row, expandPath("/me/overrides/{id}", row));
                         }});
}

void addUserEntities() {
    {
        EntityDef e;
        e.id = "catalog";
        e.name = _("MCP server catalog");
        e.listPath = "/me/catalog";
        e.columns = {{"name", _("Name"), 26},         {"selected", _("Subscr."), 7}, {"permitted", _("Allowed"), 8},
                     {"enabled", _("Enabled"), 8},    {"has_user_override", _("Own cfg"), 8},
                     {"access_request_status", _("Request"), 9}, {"category", _("Category"), 14},
                     {"label", _("Label"), 24}};
        e.actions.push_back(toggleSelection("/me/selections/{id}"));
        e.actions.push_back(requestAction(_("Request access"), 'a', "POST", "/me/access-requests/{id}"));
        addConfigurationActions(e);
        e.actions.push_back({_("Create private instance..."), 'c', createInstance});
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "instances";
        e.name = _("My private instances");
        e.listPath = "/me/instances";
        e.columns = {{"id", "ID", 5}, {"name", _("Name"), 26}, {"parent_name", _("Server"), 22},
                     {"selected", _("Subscr."), 7}, {"label", _("Label"), 24}};
        e.updatePath = e.deletePath = "/me/instances/{id}";
        e.updateMethod = "PATCH";
        e.deleteQuestion = _("Delete the private instance {name} with its configuration and credentials?");
        e.editFields = {required(field("label", _("Label")))};
        e.actions.push_back(toggleSelection("/me/selections/{id}"));
        addConfigurationActions(e);
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "requests";
        e.name = _("My access requests");
        e.listPath = "/me/access-requests";
        e.rowName = "{server_name}";
        e.columns = {{"server_name", _("Server"), 30}, {"status", _("Status"), 10},
                     {"requested_at", _("Requested"), 20}, {"resolved_at", _("Resolved"), 20}};
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "skills";
        e.name = _("Agent Skills");
        e.listPath = "/me/skill-selections";
        // The ID is the skill's directory name, in practice the same as its name.
        e.columns = {{"selected", _("Selected"), 9}, {"name", _("Name"), 24}, {"description", _("Description"), 60}};
        auto toggle = toggleSelection("/me/skill-selections/{id}");
        toggle.label = _("Select / unselect");
        e.actions.push_back(std::move(toggle));
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "tokens";
        e.name = _("My API tokens");
        e.listPath = e.createPath = "/tokens";
        e.columns = {{"id", "ID", 5}, {"name", _("Name"), 22}, {"prefix", _("Prefix"), 12},
                     {"revoked_at", _("Revoked"), 20}, {"expires_at", _("Expires"), 20},
                     {"last_used_at", _("Last used"), 20}, {"scopes", _("Scopes"), 40}};
        e.deletePath = "/tokens/{id}";
        e.deleteQuestion = _("Revoke the API token {name} ({prefix})? Everything that uses it stops working. If it is "
                             "the token of this application, you will be disconnected.");
        e.createFields = {
            required(field("name", _("Name"))),
            required(choices(field("scopes", _("Scopes"), FieldType::List,
                                   _("Comma separated. * means an unrestricted token.")),
                             {"profile:read", "tokens:manage", "servers:read", "selections:manage",
                              "overrides:manage", "config:read", "proxy:access", "llm:access", "chat:access", "admin:read",
                              "admin:write", "*"})),
            field("expires_in_days", _("Expires in days"), FieldType::Int, _("Empty = the server's default.")),
        };
        e.onCreated = [](const json &created) {
            const std::string token = jsonToString(jsonAt(created, "token"));
            showSavable(_("New API token"),
                        std::string(_("Copy the token now, it is never shown again:")) + "\n\n" + token, token + "\n",
                        "token.txt");
        };
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "llm-models";
        e.name = _("LLM models");
        e.listPath = "/me/llm/models";
        e.columns = {{"id", "Alias", 24}, {"name", _("Name"), 24}, {"default", _("Default"), 8},
                     {"context_window", _("Context"), 9}, {"/pricing/input", _("In $/1M"), 9},
                     {"/pricing/output", _("Out $/1M"), 9}, {"supports_vision", _("Vision"), 7}};
        e.chat = true;
        g_entities.push_back(std::move(e));
    }
}

void addAdminServers() {
    EntityDef e;
    e.id = "admin-servers";
    e.name = _("Servers");
    e.listPath = e.createPath = "/admin/servers";
    e.paginated = true;
    e.columns = {{"id", "ID", 5}, {"name", _("Name"), 26}, {"enabled", _("Enabled"), 8},
                 {"transport", _("Transport"), 9}, {"install_status", _("Installed"), 12},
                 {"category", _("Category"), 14}, {"label", _("Label"), 24}};
    e.getPath = e.updatePath = e.deletePath = "/admin/servers/{id}";
    e.deleteQuestion = _("Delete the server {name}? Its settings, credentials and all private instances of the users "
                         "will be lost.");
    const std::vector<FieldDef> common = {
        field("label", _("Label")),
        field("description", _("Description")),
        field("category", _("Category")),
        required(initial(choices(field("transport", _("Transport")), {"stdio", "http", "sse"}), "stdio")),
        field("command", _("Command"), FieldType::Text, _("Program started for each user (stdio).")),
        field("args", _("Arguments"), FieldType::Json, _("JSON array, e.g. [\"--port\", \"80\"]")),
        field("url", "URL", FieldType::Text, _("Network server (http, sse).")),
        initial(field("enabled", _("Enabled"), FieldType::Bool), "true"),
        field("allow_user_override", _("Users may configure"), FieldType::Bool),
        field("auth_header_name", _("Auth header")),
        field("auth_env_key", _("Auth key"), FieldType::Text, _("Configuration key with the credential.")),
        field("request_timeout", _("Timeout (s)"), FieldType::Float),
    };
    e.createFields = common;
    e.createFields.insert(e.createFields.begin(), required(field("name", _("Name"))));
    e.editFields = common;
    e.editFields.push_back(required(field("tool_prefix", _("Tool prefix"), FieldType::Text,
                                          _("Changing it renames every tool of this server for all clients."))));
    e.actions.push_back({_("Enable / disable"), 't', [](ApiClient &client, const json &row) {
                             const bool enabled = jsonToBool(row, "enabled");
                             if (enabled && !confirm(describeRow(_("Disable the server {name} for all users?"), row))) {
                                 return false;
                             }
                             return callApi(client, {"PUT", expandPath("/admin/servers/{id}", row),
                                                     {{"enabled", !enabled}}, false});
                         }});
    g_entities.push_back(std::move(e));
}

void addAdminUsers() {
    EntityDef e;
    e.id = "admin-users";
    e.name = _("Users");
    e.listPath = e.createPath = "/admin/users";
    e.paginated = true;
    e.rowName = "{username}";
    e.columns = {{"id", "ID", 5}, {"username", _("Username"), 20}, {"is_active", _("Active"), 7},
                 {"is_admin", _("Admin"), 6}, {"mfa_enabled", "MFA", 6}, {"auth_type", _("Login"), 7},
                 {"email", "E-mail", 28}, {"display_name", _("Full name"), 24}};
    e.getPath = e.updatePath = e.deletePath = "/admin/users/{id}";
    e.deleteQuestion = _("Delete the user {username} with all their private instances, credentials and tokens?");
    const std::vector<FieldDef> limits = {
        initial(field("chat_allowed", _("Web chat allowed"), FieldType::Bool), "true"),
        field("chat_artifact_quota_mb", _("Chat file quota (MB)"), FieldType::Int),
        initial(field("chat_history_retention_days", _("Chat history (days)"), FieldType::Int), "90"),
    };
    e.createFields = {
        required(field("username", _("Username"))),
        secret(required(field("password", _("Password")))),
        field("email", "E-mail"),
        field("is_admin", _("Administrator"), FieldType::Bool),
    };
    e.createFields.insert(e.createFields.end(), limits.begin(), limits.end());
    e.editFields = {
        field("is_active", _("Active"), FieldType::Bool, _("Disabling stops the user's MCP servers.")),
        field("is_admin", _("Administrator"), FieldType::Bool),
        secret(field("password", _("New password"), FieldType::Text, _("Local accounts only. Empty = no change."))),
    };
    e.editFields.insert(e.editFields.end(), limits.begin(), limits.end());

    e.actions.push_back({_("Allowed servers..."), 'p', editUserPermissions});
    e.actions.push_back({_("Subscribed servers..."), 's', editUserSelections});
    e.actions.push_back({_("Apply template..."), 't', applyTemplate});
    const auto withServer = [](bool (*run)(ApiClient &, const json &, const std::string &)) {
        return [run](ApiClient &client, const json &row) {
            const json server = pickRow(client, "/admin/servers", _("Server"));
            return !server.is_null() &&
                   run(client, server, expandPath("/admin/users/{id}", row) + expandPath("/overrides/{id}", server));
        };
    };
    e.actions.push_back({_("Configure a server for the user..."), 'o', withServer(configureServer)});
    e.actions.push_back({_("Reset a server's configuration..."), 'x', withServer(resetServerConfiguration)});
    e.actions.push_back({_("Client configuration..."), 'c', [](ApiClient &client, const json &row) {
                             showClientConfig(client, expandPath("/admin/users/{id}/config/", row));
                             return false;
                         }});
    EntityAction revoke = requestAction(_("Revoke all tokens"), 'k', "POST", "/admin/users/{id}/revoke-tokens",
                                      _("Revoke all proxy URLs, API and OAuth tokens of {username} and stop their "
                                        "MCP servers? Every client must be configured again."));
    // Nothing in the list shows the result, so say it.
    revoke.run = [request = revoke.run](ApiClient &client, const json &row) {
        const bool done = request(client, row);
        if (done) {
            showInfo(_("Done."));
        }
        return done;
    };
    e.actions.push_back(std::move(revoke));
    g_entities.push_back(std::move(e));
}

void addAdminOthers() {
    {
        EntityDef e;
        e.id = "admin-requests";
        e.name = _("Access requests");
        e.listPath = "/admin/access-requests";
        e.paginated = true;
        e.rowName = "{username} -> {server_name}";
        e.columns = {{"username", _("Username"), 20}, {"server_name", _("Server"), 28}, {"status", _("Status"), 10},
                     {"requested_at", _("Requested"), 20}, {"resolved_at", _("Resolved"), 20}};
        e.switches = {{_("Status"), 'f', "status", {"pending", "all", "approved", "denied"}}};
        e.actions.push_back(requestAction(_("Approve"), 'a', "POST",
                                          "/admin/access-requests/{user_id}/{server_id}/approve",
                                          _("Allow {username} to use the server {server_name}?")));
        e.actions.push_back(requestAction(_("Deny"), 'x', "POST",
                                          "/admin/access-requests/{user_id}/{server_id}/deny",
                                          _("Deny {username} the server {server_name}?")));
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "admin-templates";
        e.name = _("Configuration templates");
        e.listPath = e.createPath = "/admin/templates";
        e.paginated = true;
        e.columns = {{"id", "ID", 5}, {"name", _("Name"), 24}, {"label", _("Label"), 28},
                     {"description", _("Description"), 40}};
        e.getPath = e.updatePath = e.deletePath = "/admin/templates/{id}";
        e.createFields = {required(field("name", _("Name"))), field("label", _("Label")),
                          field("description", _("Description"))};
        e.editFields = {field("label", _("Label")), field("description", _("Description"))};
        e.actions.push_back({_("Servers of the template..."), 's', editTemplateServers});
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "admin-instances";
        e.name = _("Private instances of all users");
        e.listPath = "/admin/instances";
        e.columns = {{"id", "ID", 5}, {"name", _("Name"), 26}, {"owner", _("Owner"), 18},
                     {"parent_name", _("Server"), 22}, {"selected", _("Subscr."), 7}, {"label", _("Label"), 24}};
        e.deletePath = "/admin/instances/{id}";
        e.deleteQuestion = _("Delete the instance {name} of the user {owner} with its configuration and credentials?");
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "admin-llm-models";
        e.name = _("LLM models (admin)");
        e.listPath = e.createPath = "/admin/llm/models";
        e.rowName = "{id}";
        e.columns = {{"id", "Alias", 24}, {"provider", _("Provider"), 11}, {"enabled", _("Enabled"), 8},
                     {"default", _("Default"), 8}, {"context_window", _("Context"), 9},
                     {"/pricing/input", _("In $/1M"), 9}, {"/pricing/output", _("Out $/1M"), 9},
                     {"upstream_model", _("Upstream model"), 32}};
        // The alias is called "id" in the answers.
        e.updatePath = e.deletePath = "/admin/llm/models/{id}";
        e.updateMethod = "PATCH";
        const char *priceHelp = _("USD per 1M tokens. A manual price switches automatic prices off.");
        const std::vector<FieldDef> common = {
            field("upstream_model", _("Upstream model")),
            choices(field("provider", _("Provider")), {"local", "openrouter"}),
            from(field("display_name", _("Display name")), "name"),
            initial(field("enabled", _("Enabled"), FieldType::Bool), "true"),
            field("default", _("Default"), FieldType::Bool, _("To change it, set another model as the default.")),
            field("context_window", _("Context window"), FieldType::Int),
            field("max_input_tokens", _("Max. input tokens"), FieldType::Int),
            field("max_output_tokens", _("Max. output tokens"), FieldType::Int),
            field("supports_vision", _("Vision"), FieldType::Bool),
            from(field("price_input", _("Input price"), FieldType::Float, priceHelp), "/pricing/input"),
            from(field("price_output", _("Output price"), FieldType::Float, priceHelp), "/pricing/output"),
            from(field("price_cache_read", _("Cached input price"), FieldType::Float, priceHelp), "/pricing/cacheRead"),
            field("price_auto", _("Automatic price"), FieldType::Bool),
            field("reasoning_efforts", _("Reasoning efforts"), FieldType::List, "low, medium, high"),
            field("thinking_toggle", _("Thinking can be off"), FieldType::Bool),
            field("sort", _("Order"), FieldType::Int),
        };
        e.createFields = common;
        e.createFields.insert(e.createFields.begin(), required(field("alias", "Alias")));
        e.editFields = common;
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "admin-llm-backends";
        e.name = _("LLM backends");
        e.listPath = e.createPath = "/admin/llm/backends";
        e.columns = {{"name", _("Name"), 18}, {"base_url", "URL", 34}, {"enabled", _("Enabled"), 8},
                     {"priority", _("Priority"), 8}, {"inflight", _("Running"), 8},
                     {"max_parallel", _("Limit"), 6}, {"last_error", _("Last error"), 40}};
        e.updatePath = e.deletePath = "/admin/llm/backends/{name}";
        e.updateMethod = "PATCH";
        const std::vector<FieldDef> common = {
            required(field("base_url", "URL", FieldType::Text, "http://host:8080/v1")),
            secret(field("api_key", _("API key"), FieldType::Text, _("Empty = no change."))),
            field("timeout", _("Timeout (s)"), FieldType::Int),
            field("max_parallel", _("Parallel requests"), FieldType::Int),
            field("priority", _("Priority"), FieldType::Int),
            initial(field("enabled", _("Enabled"), FieldType::Bool), "true"),
        };
        e.createFields = common;
        e.createFields.insert(e.createFields.begin(), required(field("name", _("Name"))));
        e.editFields = common;
        g_entities.push_back(std::move(e));
    }
    {
        EntityDef e;
        e.id = "admin-audit";
        e.name = _("Audit log");
        e.listPath = "/audit-log";
        e.paginated = true;
        e.rowName = "#{id}";
        e.columns = {{"timestamp", _("Time"), 19}, {"action", _("Action"), 18}, {"result", _("Result"), 8},
                     {"user_id", _("User"), 5}, {"server_name", _("Server"), 20},
                     {"error_message", _("Message"), 80}, {"source_ip", "IP", 16}};
        e.switches = {{_("Errors only"), 'x', "errors_only", {"", "on"}}};
        g_entities.push_back(std::move(e));
    }
}

// Things the server accepted but wants the administrator to know.
void showWarnings(const json &data) {
    std::string text = jsonToString(jsonAt(data, "secrets_error"));
    for (const auto &w : jsonAt(data, "warnings")) {
        text += (text.empty() ? "" : "\n") + jsonToString(w);
    }
    if (!text.empty()) {
        showInfo(text);
    }
}

} // namespace

void registerEntities() {
    g_entities.clear();
    addUserEntities();
    addAdminServers();
    addAdminUsers();
    addAdminOthers();
}

const EntityDef *findEntity(const std::string &id) {
    for (const auto &e : g_entities) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

namespace {

std::string cellText(const json &row, const ColumnDef &column) {
    const auto value = jsonAt(row, column.key);
    return sanitize(value.is_boolean() ? (value.get<bool>() ? _("yes") : "-") : jsonToString(value));
}

} // namespace

std::vector<int> columnWidths(const EntityDef &def, const std::vector<json> &rows, int width) {
    std::vector<int> preferred;
    std::vector<int> needed;
    for (const auto &c : def.columns) {
        int need = strwidth(c.title);
        for (const auto &row : rows) {
            need = std::max(need, static_cast<int>(strwidth(cellText(row, c))));
        }
        preferred.push_back(c.width);
        needed.push_back(need);
    }
    return fitColumns(preferred, needed, width - static_cast<int>(def.columns.size()));
}

std::string formatHeader(const EntityDef &def, const std::vector<int> &widths) {
    std::string out;
    for (std::size_t i = 0; i < def.columns.size(); ++i) {
        out += fit(def.columns[i].title, widths[i]) + " ";
    }
    return out;
}

std::string formatRow(const EntityDef &def, const json &row, const std::vector<int> &widths) {
    std::string out;
    for (std::size_t i = 0; i < def.columns.size(); ++i) {
        out += fit(cellText(row, def.columns[i]), widths[i]) + " ";
    }
    return out;
}

std::string describeRow(const std::string &text, const json &row) {
    std::string out;
    std::size_t pos = 0;
    while (true) {
        const auto open = text.find('{', pos);
        const auto close = open == std::string::npos ? open : text.find('}', open);
        if (close == std::string::npos) {
            return out + text.substr(pos);
        }
        out += text.substr(pos, open - pos) + sanitize(jsonToString(jsonAt(row, text.substr(open + 1, close - open - 1))));
        pos = close + 1;
    }
}

bool createEntity(ApiClient &client, const EntityDef &def) {
    if (def.createPath.empty()) {
        return false;
    }
    FormSpec spec;
    spec.title = def.name + ": " + _("new");
    spec.fields = def.createFields;
    ApiResponse created;
    if (!runForm(spec, [&](const json &body, const FieldValues &) {
            return callApi(client, {"POST", def.createPath, body, false}, &created);
        })) {
        return false;
    }
    showWarnings(created.data);
    if (def.onCreated) {
        def.onCreated(created.data);
    }
    return true;
}

bool editEntity(ApiClient &client, const EntityDef &def, json row) {
    if (def.updatePath.empty()) {
        return false;
    }
    if (!def.getPath.empty()) { // the list may be old
        ApiResponse r;
        if (!callApi(client, {"GET", expandPath(def.getPath, row), nullptr, false}, &r)) {
            return false;
        }
        row = std::move(r.data);
    }
    FormSpec spec;
    spec.title = def.name + ": " + describeRow(def.rowName, row);
    spec.fields = def.editFields;
    spec.create = false;
    spec.row = row;
    ApiResponse saved;
    if (!runForm(spec, [&](const json &body, const FieldValues &) {
            return body.empty() || callApi(client, {def.updateMethod, expandPath(def.updatePath, row), body, false}, &saved);
        })) {
        return false;
    }
    showWarnings(saved.data);
    return true;
}

bool deleteEntity(ApiClient &client, const EntityDef &def, const json &row) {
    if (def.deletePath.empty()) {
        return false;
    }
    const std::string question = def.deleteQuestion.empty() ? _("Delete") + (" " + def.rowName + "?") : def.deleteQuestion;
    return confirm(describeRow(question, row)) &&
           callApi(client, {"DELETE", expandPath(def.deletePath, row), nullptr, false});
}

bool chooseAction(ApiClient &client, const EntityDef &def, const json &row) {
    if (def.actions.empty()) {
        return false;
    }
    std::vector<std::string> labels;
    for (const auto &a : def.actions) {
        labels.push_back(std::string(1, a.hotkey) + "  " + a.label);
    }
    const int i = pickIndex(labels, describeRow(def.rowName, row));
    return i >= 0 && def.actions[static_cast<std::size_t>(i)].run(client, row);
}

} // namespace mcpracktui

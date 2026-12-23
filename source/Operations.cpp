#include "mcpracktui/Operations.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <ctime>
#include <map>
#include <set>
#include <sstream>

namespace mcpracktui {

using nlohmann::json;

namespace {

std::string text(const json &row, const std::string &key) {
    return jsonToString(jsonAt(row, key));
}

std::string serverLabel(const json &server) {
    const std::string label = text(server, "label");
    std::string out = text(server, "name");
    if (!label.empty() && label != out) {
        out += "  (" + label + ")";
    }
    return out;
}

// Catalog servers without the users' private instances.
bool loadServers(ApiClient &client, bool enabledOnly, std::vector<json> &servers) {
    const ApiResponse r = client.fetchAll("/admin/servers");
    if (!r.ok) {
        showError(r.error);
        return false;
    }
    for (const auto &s : r.data) {
        if (!jsonToBool(s, "is_instance") && (!enabledOnly || jsonToBool(s, "enabled"))) {
            servers.push_back(s);
        }
    }
    return true;
}

} // namespace

bool configureServer(ApiClient &client, const json &server, const std::string &overridePath) {
    const std::string name = text(server, "name");
    ApiResponse schema;
    ApiResponse current;
    if (!callApi(client, {"GET", expandPath("/servers/{id}/configuration-schema", server), nullptr, false}, &schema) ||
        !callApi(client, {"GET", overridePath, nullptr, false}, &current)) {
        return false;
    }
    // Only the names: the values are never asked for (no ?reveal=1).
    std::set<std::string> configured;
    for (const auto &key : jsonAt(current.data, "env_keys")) {
        configured.insert(jsonToString(key));
    }
    const auto secretKeys = jsonAt(current.data, "secret_keys");

    FormSpec spec;
    spec.title = std::string(_("Configuration:")) + " " + sanitize(name);
    std::set<std::string> known;
    for (const auto &p : jsonAt(schema.data, "properties")) {
        FieldDef f;
        f.key = text(p, "key");
        known.insert(f.key);
        f.label = (configured.count(f.key) != 0 ? "+ " : "  ") + f.key + (jsonToBool(p, "required") ? " *" : "");
        f.secret = jsonToBool(p, "sensitive");
        f.help = text(p, "description");
        const std::string fallback = f.secret ? "" : text(p, "default");
        if (!fallback.empty()) {
            f.help = std::string(_("Default:")) + " " + fallback + ". " + f.help;
        }
        for (const auto &choice : jsonAt(p, "choices")) {
            f.choices.push_back(jsonToString(choice));
        }
        if (f.choices.empty() && text(p, "type") == "boolean") {
            f.choices = {"true", "false"};
        }
        spec.fields.push_back(std::move(f));
    }
    for (const auto &key : configured) {
        if (known.count(key) == 0) {
            FieldDef f;
            f.key = key;
            f.label = "+ " + key;
            f.secret = std::find(secretKeys.begin(), secretKeys.end(), json(key)) != secretKeys.end();
            spec.fields.push_back(std::move(f));
        }
    }
    if (spec.fields.empty()) {
        showInfo(_("This server declares no configuration keys."));
        return false;
    }
    if (!configured.empty()) {
        showInfo(_("Keys marked + already have a value, which is not shown. Saving replaces the whole "
                   "configuration: enter every value you want to keep."));
    }

    return runForm(spec, [&](const json &, const FieldValues &values) {
        json env = json::object();
        std::string lost;
        for (const auto &f : spec.fields) {
            const std::string &value = values.at(f.key);
            if (!value.empty()) {
                env[f.key] = value;
            } else if (configured.count(f.key) != 0) {
                lost += "\n- " + f.key;
            }
        }
        if (env.empty()) {
            showError(_("Enter at least one value. To return to the defaults use the reset action."));
            return false;
        }
        if (!lost.empty() && !confirm(std::string(_("These configured keys were left empty and will be REMOVED:")) +
                                      lost + "\n" + _("Continue?"))) {
            return false;
        }
        return callApi(client, {"PUT", overridePath, {{"env", env}}, false});
    });
}

bool resetServerConfiguration(ApiClient &client, const json &server, const std::string &overridePath) {
    return confirm(sanitize(text(server, "name")) + "\n" +
                   _("Delete the individual configuration of this server, including its credentials, and return to "
                     "the defaults?")) &&
           callApi(client, {"DELETE", overridePath, nullptr, false});
}

bool createInstance(ApiClient &client, const json &server) {
    FormSpec spec;
    spec.title = std::string(_("Private instance of")) + " " + sanitize(text(server, "name"));
    spec.fields = {
        {"short_name", _("Short name"), FieldType::Text, "", true, false, _("Letters, digits and dashes."), {}, ""},
        {"label", _("Label"), FieldType::Text, "", false, false, "", {}, ""},
        {"subscribe", _("Subscribe"), FieldType::Bool, "true", false, false, "", {}, ""},
    };
    return runForm(spec, [&](const json &body, const FieldValues &) {
        return callApi(client, {"POST", expandPath("/me/servers/{id}/instances", server), body, false});
    });
}

void showClientConfig(ApiClient &client, const std::string &configPath) {
    const std::vector<std::string> clients = {"cline",  "claude-code", "claude",   "codex",  "cursor", "vscode",
                                              "copilot", "vibe",       "opencode", "hermes", "omp"};
    const int i = pickIndex(clients, _("Client application"));
    if (i < 0) {
        return;
    }
    const int mode = pickIndex({_("One aggregate URL for all servers"), _("One URL per server")}, _("Mode"));
    if (mode < 0) {
        return;
    }
    ApiResponse r;
    if (!callApi(client,
                 {"GET", configPath + clients[static_cast<std::size_t>(i)] + (mode == 1 ? "?mode=servers" : ""),
                  nullptr, false},
                 &r)) {
        return;
    }
    const json config = jsonAt(r.data, "config");
    const std::string filename = text(r.data, "filename");
    // Clients whose file is not JSON (Codex: TOML) get the ready-made text as
    // well; it carries no tokens, only the name of an environment variable.
    const std::string content = text(r.data, "text");
    showSavable(clients[static_cast<std::size_t>(i)] + ": " + filename,
                content.empty() ? std::string(_("Access tokens are hidden here (***); the saved file contains them.")) +
                                      "\n\n" + maskSecrets(config).dump(2)
                                : content,
                content.empty() ? config.dump(2) + "\n" : content, filename);
}

void showLlmUsage(ApiClient &client, bool admin) {
    char month[16] = {};
    const std::time_t now = std::time(nullptr);
    std::strftime(month, sizeof(month), "%Y-%m", std::gmtime(&now));

    std::vector<std::string> groups = {"model", "client", "day", "month"};
    if (admin) {
        groups.insert(groups.begin(), "user");
        groups.push_back("backend");
    }
    FormSpec spec;
    spec.saves = false;
    spec.title = admin ? _("LLM usage of all users") : _("My LLM usage");
    spec.fields = {
        {"month", _("Month"), FieldType::Text, month, true, false, "YYYY-MM", {}, ""},
        {"group_by", _("Group by"), FieldType::Text, groups.front(), true, false, "", groups, ""},
    };
    ApiResponse r;
    if (!runForm(spec, [&](const json &, const FieldValues &v) {
            return callApi(client,
                           {"GET",
                            std::string(admin ? "/admin/llm/usage" : "/me/llm/usage") + "?month=" +
                                urlEncode(trim(v.at("month"))) + "&group_by=" + urlEncode(trim(v.at("group_by"))),
                            nullptr, false},
                           &r);
        })) {
        return;
    }
    std::ostringstream out;
    const auto line = [&](const json &row, const std::string &key) {
        out << fit(sanitize(key), 30) << fit(text(row, "calls"), 9) << fit(text(row, "prompt_tokens"), 13)
            << fit(text(row, "completion_tokens"), 13) << text(row, "cost_usd") << '\n';
    };
    out << text(r.data, "from") << " - " << text(r.data, "to") << "\n\n"
        << fit(text(r.data, "group_by"), 30) << fit(_("Calls"), 9) << fit(_("Input tok."), 13)
        << fit(_("Output tok."), 13) << "USD\n";
    for (const auto &row : jsonAt(r.data, "rows")) {
        line(row, text(row, "key"));
    }
    out << '\n';
    line(jsonAt(r.data, "total"), _("Total"));
    showText(spec.title, out.str());
}

bool editUserPermissions(ApiClient &client, const json &user) {
    ApiResponse detail;
    std::vector<json> servers;
    if (!callApi(client, {"GET", expandPath("/admin/users/{id}", user), nullptr, false}, &detail) ||
        !loadServers(client, true, servers)) {
        return false;
    }
    const auto permissions = jsonAt(detail.data, "permissions");
    const bool explicitRows = permissions.is_object() && !permissions.empty();
    // Without a rule an administrator may use everything, others nothing
    // (STRICT_SERVER_PERMISSIONS, the default).
    const bool fallback = jsonToBool(detail.data, "is_admin");
    std::vector<CheckItem> items;
    for (const auto &s : servers) {
        items.push_back({serverLabel(s), jsonToBool(permissions, text(s, "id"), fallback)});
    }
    if (!explicitRows) {
        showInfo(_("This user has no explicit permissions yet; the server's default applies. Saving creates a rule "
                   "for every server."));
    }
    if (!runChecklist(std::string(_("Allowed servers:")) + " " + sanitize(text(user, "username")), items)) {
        return false;
    }
    // The API replaces the whole list and ALLOWS every server missing from the
    // request, so each one is always sent.
    json map = json::object();
    for (std::size_t i = 0; i < servers.size(); ++i) {
        map[text(servers[i], "id")] = items[i].checked;
    }
    return callApi(client, {"PUT", expandPath("/admin/users/{id}", user), {{"permissions", map}}, false});
}

bool editUserSelections(ApiClient &client, const json &user) {
    const std::string path = expandPath("/admin/users/{id}/selections", user);
    ApiResponse current;
    std::vector<json> servers;
    if (!callApi(client, {"GET", path, nullptr, false}, &current) || !loadServers(client, true, servers)) {
        return false;
    }
    std::vector<json> ids;
    std::vector<CheckItem> items;
    std::map<std::string, std::string> selected;
    for (const auto &row : current.data) {
        selected[text(row, "server_id")] = text(row, "server_name");
    }
    for (const auto &s : servers) {
        ids.push_back(jsonAt(s, "id"));
        items.push_back({serverLabel(s), selected.erase(text(s, "id")) != 0});
    }
    // Private instances and disabled servers: listed so that saving keeps them.
    for (const auto &row : current.data) {
        if (selected.count(text(row, "server_id")) != 0) {
            ids.push_back(jsonAt(row, "server_id"));
            items.push_back({text(row, "server_name"), true});
        }
    }
    if (!runChecklist(std::string(_("Subscribed servers:")) + " " + sanitize(text(user, "username")), items)) {
        return false;
    }
    json chosen = json::array();
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (items[i].checked) {
            chosen.push_back(ids[i]);
        }
    }
    ApiResponse saved;
    if (!callApi(client, {"PUT", path, {{"server_ids", chosen}}, false}, &saved)) {
        return false;
    }
    if (jsonAt(saved.data, "server_ids").size() != chosen.size()) {
        showInfo(_("Some servers were not subscribed because the user is not allowed to use them."));
    }
    return true;
}

bool applyTemplate(ApiClient &client, const json &user) {
    const json t = pickRow(client, "/admin/templates", _("Template"));
    if (t.is_null() ||
        !confirm(sanitize(text(t, "name") + " -> " + text(user, "username")) + "\n" +
                   _("Replace the user's permissions and subscriptions with this template? Individual credentials "
                     "are kept.")) ||
        !callApi(client, {"POST", expandPath("/admin/users/{id}/apply-template", user),
                            {{"template_id", jsonAt(t, "id")}}, false})) {
        return false;
    }
    showInfo(_("Done."));
    return true;
}

bool editTemplateServers(ApiClient &client, const json &configTemplate) {
    const std::string path = expandPath("/admin/templates/{id}", configTemplate);
    ApiResponse detail;
    std::vector<json> servers;
    if (!callApi(client, {"GET", path, nullptr, false}, &detail) || !loadServers(client, false, servers)) {
        return false;
    }
    std::map<std::string, json> entries;
    for (const auto &e : jsonAt(detail.data, "servers")) {
        entries[text(e, "server_id")] = e;
    }
    std::vector<CheckItem> allowed;
    for (const auto &s : servers) {
        allowed.push_back({serverLabel(s), jsonToBool(entries[text(s, "id")], "is_allowed")});
    }
    const std::string name = sanitize(text(configTemplate, "name"));
    if (!runChecklist(name + " 1/2: " + _("allowed servers"), allowed)) {
        return false;
    }
    std::vector<CheckItem> selected;
    std::vector<std::size_t> index;
    for (std::size_t i = 0; i < servers.size(); ++i) {
        if (allowed[i].checked) {
            selected.push_back({allowed[i].label, jsonToBool(entries[text(servers[i], "id")], "is_selected")});
            index.push_back(i);
        }
    }
    if (!selected.empty() && !runChecklist(name + " 2/2: " + _("subscribed servers"), selected)) {
        return false;
    }
    std::set<std::size_t> chosen;
    for (std::size_t i = 0; i < selected.size(); ++i) {
        if (selected[i].checked) {
            chosen.insert(index[i]);
        }
    }
    json list = json::array();
    for (std::size_t i = 0; i < servers.size(); ++i) {
        list.push_back({{"server_id", jsonAt(servers[i], "id")},
                        {"is_allowed", allowed[i].checked},
                        {"is_selected", chosen.count(i) != 0}});
    }
    return callApi(client, {"PUT", path, {{"servers", list}}, false});
}

bool editConnection(ApiClient &client) {
    const Settings old = client.settings();
    FormSpec spec;
    spec.title = _("Connection to mcprack");
    spec.create = false;
    spec.row = {{"url", old.url}, {"insecure", old.allowInsecure}};
    spec.fields = {
        {"url", _("mcprack URL"), FieldType::Text, "", true, false, "https://mcprack.example.com", {}, ""},
        {"token", _("API token"), FieldType::Text, "", false, true,
         _("Create it in the web UI: user menu, API tokens. Empty keeps the current token for the same URL."), {}, ""},
        {"insecure", _("Allow plain http"), FieldType::Bool, "", false, false,
         _("Only on a trusted private network: the token travels unencrypted."), {}, ""},
    };
    return runForm(spec, [&](const json &, const FieldValues &v) {
        Settings s = old;
        s.url = trim(v.at("url"));
        while (!s.url.empty() && s.url.back() == '/') {
            s.url.pop_back();
        }
        s.allowInsecure = v.at("insecure") == "true";
        s.token = trim(v.at("token"));
        if (s.token.empty() && s.url == old.url) {
            s.token = old.token; // never carried over to another host
        }
        const std::string error = validateSettings(s);
        if (!error.empty()) {
            showError(error);
            return false;
        }
        ApiClient probe;
        probe.configure(s);
        const ApiResponse r = probe.get("/me");
        if (!r.ok && !confirm(r.error + "\n" + _("Save the connection anyway?"))) {
            return false;
        }
        const std::string failed = saveSettings(s);
        if (!failed.empty()) {
            showError(s.file + ": " + failed);
            return false;
        }
        client.configure(s);
        return true;
    });
}

} // namespace mcpracktui

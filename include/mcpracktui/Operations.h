#pragma once

#include "mcpracktui/ApiClient.h"

#include <string>

#include <nlohmann/json.hpp>

// Multi-step operations that are more than one form or one request.
namespace mcpracktui {

// `overridePath` is /me/overrides/7 or /admin/users/3/overrides/7.
bool configureServer(ApiClient &client, const nlohmann::json &server, const std::string &overridePath);
bool resetServerConfiguration(ApiClient &client, const nlohmann::json &server, const std::string &overridePath);

bool createInstance(ApiClient &client, const nlohmann::json &server);

// `configPath` is /me/config/ or /admin/users/3/config/.
void showClientConfig(ApiClient &client, const std::string &configPath);
void showLlmUsage(ApiClient &client, bool admin);

bool editUserPermissions(ApiClient &client, const nlohmann::json &user);
bool editUserSelections(ApiClient &client, const nlohmann::json &user);
bool applyTemplate(ApiClient &client, const nlohmann::json &user);
bool editTemplateServers(ApiClient &client, const nlohmann::json &configTemplate);

// Asks for the URL and token, tests and stores them.
bool editConnection(ApiClient &client);

} // namespace mcpracktui

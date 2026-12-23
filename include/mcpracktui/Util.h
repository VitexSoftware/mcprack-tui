#pragma once

#include <string>

#include <nlohmann/json.hpp>

// Helpers without any Turbo Vision dependency (unit-tested in tests/).
namespace mcpracktui {

// `path` is an object key, or a JSON pointer when it starts with '/'.
nlohmann::json jsonAt(const nlohmann::json &obj, const std::string &path);
std::string jsonToString(const nlohmann::json &v);
bool jsonToBool(const nlohmann::json &obj, const std::string &path, bool fallback = false);
int jsonToInt(const nlohmann::json &obj, const std::string &path, int fallback = 0);

// Text from the server goes to a terminal: control characters become spaces.
std::string sanitize(const std::string &text);
std::string trim(const std::string &text);

std::string urlEncode(const std::string &text);
// "/admin/servers/{id}" + row -> "/admin/servers/7"; values are percent-encoded.
std::string expandPath(const std::string &pathTemplate, const nlohmann::json &row);

// Copy of a client configuration fit for the screen: signed path tokens in
// URLs and literal header values are replaced with "***".
nlohmann::json maskSecrets(const nlohmann::json &config);

// The running binary; empty when the system does not tell.
std::string executablePath();
std::string expandHome(const std::string &path);
std::string defaultExportPath(const std::string &filename);
// Atomic write with mode 0600; a symlink stays a symlink. Empty = success.
std::string writePrivateFile(const std::string &path, const std::string &content);

} // namespace mcpracktui

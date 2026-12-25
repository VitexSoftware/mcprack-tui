#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <cstdint>
#include <string>
#include <vector>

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
// Invisible and text-direction characters written as <U+202E>, for text the
// user decides by.
std::string showHidden(const std::string &text);
// "12.3 s"; empty when not measured.
std::string formatSeconds(long ms);
// Local time of day; with the date when it is not today.
std::string formatClock(std::int64_t time);

std::string trim(const std::string &text);

// Column widths for a table `available` cells wide, one blank after each
// column not counted. A column is as wide as its content needs, up to its
// preferred width; space left over goes to the columns that are still cut.
std::vector<int> fitColumns(const std::vector<int> &preferred, const std::vector<int> &needed, int available);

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
// Creates <data>/mcprack-tui, `base` and `directory` in it with mode 0700.
// Empty = success.
std::string makePrivateDirectories(const std::string &base, const std::string &directory);
// A new file name starting with `time`: digits, hex and '-'.
std::string newFileId(std::int64_t time);


// "id" of the `shown` rows which are not `unchecked`, in the shown order.
std::vector<std::string> checkedModels(const std::vector<nlohmann::json> &rows, const std::vector<std::size_t> &shown,
                                       const std::set<std::string> &unchecked);

struct GridCell {
    int x, y, width, height;
};

// `count` cells filling an area, row by row, the last row stretched. Empty
// when they would be smaller than the smallest window.
std::vector<GridCell> gridCells(int width, int height, int count, int minWidth = 16, int minHeight = 6);

} // namespace mcpracktui

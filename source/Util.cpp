#include "mcpracktui/Util.h"

#include <cstdio>
#include <cstdint>
#include <ctime>
#include <random>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <locale>
#include <sstream>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/sysctl.h>
#endif

namespace mcpracktui {

namespace fs = std::filesystem;

nlohmann::json jsonAt(const nlohmann::json &obj, const std::string &path) {
    if (!path.empty() && path[0] == '/') {
        const nlohmann::json::json_pointer ptr(path);
        return obj.contains(ptr) ? obj.at(ptr) : nlohmann::json();
    }
    if (obj.is_object()) {
        const auto it = obj.find(path);
        if (it != obj.end()) {
            return *it;
        }
    }
    return {};
}

std::string jsonToString(const nlohmann::json &v) {
    if (v.is_null()) {
        return {};
    }
    if (v.is_string()) {
        return v.get<std::string>();
    }
    if (v.is_number_float()) {
        std::ostringstream out; // always a decimal point, whatever the locale
        out.imbue(std::locale::classic());
        out.precision(10);
        out << v.get<double>();
        return out.str();
    }
    return v.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

bool jsonToBool(const nlohmann::json &obj, const std::string &path, bool fallback) {
    const auto v = jsonAt(obj, path);
    return v.is_boolean() ? v.get<bool>() : fallback;
}

int jsonToInt(const nlohmann::json &obj, const std::string &path, int fallback) {
    const auto v = jsonAt(obj, path);
    return v.is_number_integer() ? v.get<int>() : fallback;
}

std::string sanitize(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x20 || c == 0x7f) {
            out.push_back(' ');
        } else if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) >= 0x80 &&
                   static_cast<unsigned char>(text[i + 1]) < 0xA0) {
            out.push_back(' '); // C1 control character (U+0080..U+009F)
            ++i;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

std::string showHidden(const std::string &text) {
    const auto hidden = [](std::uint32_t c) {
        return c == 0xAD || c == 0x61C || c == 0x180E || (c >= 0x200B && c <= 0x200F) ||
               (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF ||
               (c >= 0xE0000 && c <= 0xE007F);
    };
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t length = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (length == 1 || i + length > text.size()) {
            out.push_back(text[i++]);
            continue;
        }
        std::uint32_t code = lead & (0x7Fu >> length);
        for (std::size_t k = 1; k < length; ++k) {
            code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
        }
        if (hidden(code)) {
            char buffer[16];
            std::snprintf(buffer, sizeof buffer, "<U+%04X>", static_cast<unsigned>(code));
            out += buffer;
        } else {
            out.append(text, i, length);
        }
        i += length;
    }
    return out;
}

std::string formatClock(std::int64_t time) {
    const auto format = [](std::int64_t at, const char *pattern) {
        const std::time_t seconds = static_cast<std::time_t>(at);
        std::tm local{};
        char out[32] = "";
        if (localtime_r(&seconds, &local) != nullptr) {
            std::strftime(out, sizeof out, pattern, &local);
        }
        return std::string(out);
    };
    const bool today = format(time, "%F") == format(std::time(nullptr), "%F");
    return format(time, today ? "%T" : "%F %T");
}

std::string formatSeconds(long ms) {
    return ms < 0 ? std::string() : std::to_string(ms / 1000) + "." + std::to_string(ms / 100 % 10) + " s";
}

std::string trim(const std::string &text) {
    const char *ws = " \t\r\n";
    const auto b = text.find_first_not_of(ws);
    return b == std::string::npos ? std::string() : text.substr(b, text.find_last_not_of(ws) - b + 1);
}

std::vector<int> fitColumns(const std::vector<int> &preferred, const std::vector<int> &needed, int available) {
    std::vector<int> widths(preferred.size());
    for (std::size_t i = 0; i < preferred.size(); ++i) {
        widths[i] = std::min(preferred[i], needed[i]);
        available -= widths[i];
    }
    // One cell at a time, so several cut columns grow evenly.
    for (bool grown = true; grown && available > 0;) {
        grown = false;
        for (std::size_t i = 0; i < widths.size() && available > 0; ++i) {
            if (widths[i] < needed[i]) {
                ++widths[i];
                --available;
                grown = true;
            }
        }
    }
    return widths;
}

std::string urlEncode(const std::string &text) {
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::string expandPath(const std::string &pathTemplate, const nlohmann::json &row) {
    std::string out;
    std::size_t pos = 0;
    while (pos < pathTemplate.size()) {
        const auto open = pathTemplate.find('{', pos);
        const auto close = open == std::string::npos ? open : pathTemplate.find('}', open);
        if (close == std::string::npos) {
            break;
        }
        out += pathTemplate.substr(pos, open - pos);
        out += urlEncode(jsonToString(jsonAt(row, pathTemplate.substr(open + 1, close - open - 1))));
        pos = close + 1;
    }
    return out + pathTemplate.substr(pos);
}

namespace {

std::string maskUrl(const std::string &url) {
    const auto scheme = url.find("://");
    if (scheme == std::string::npos) {
        return url;
    }
    std::string out = url.substr(0, scheme + 3);
    std::size_t pos = scheme + 3;
    bool host = true;
    while (pos <= url.size()) {
        const auto end = std::min(url.find_first_of("/?&", pos), url.size());
        const std::string part = url.substr(pos, end - pos);
        out += (!host && part.size() >= 20) ? "***" : part;
        if (end < url.size()) {
            out.push_back(url[end]);
        }
        host = false;
        pos = end + 1;
    }
    return out;
}

nlohmann::json maskNode(const nlohmann::json &node, bool secretValues) {
    if (node.is_object()) {
        nlohmann::json out = nlohmann::json::object();
        for (auto it = node.begin(); it != node.end(); ++it) {
            out[it.key()] = maskNode(it.value(), secretValues || it.key() == "headers" || it.key() == "env");
        }
        return out;
    }
    if (node.is_array()) {
        nlohmann::json out = nlohmann::json::array();
        for (const auto &item : node) {
            out.push_back(maskNode(item, secretValues));
        }
        return out;
    }
    if (node.is_string()) {
        const auto text = node.get<std::string>();
        if (secretValues) {
            // "${MCPRACK_TOKEN}" is a reference, not a credential.
            const bool reference = text.find("${") != std::string::npos || text.find("{env:") != std::string::npos;
            return reference ? text : std::string("***");
        }
        return maskUrl(text);
    }
    return node;
}

} // namespace

nlohmann::json maskSecrets(const nlohmann::json &config) {
    return maskNode(config, false);
}

std::string executablePath() {
    char buf[PATH_MAX];
#if defined(__FreeBSD__)
    const int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
    std::size_t size = sizeof(buf);
    if (::sysctl(mib, 4, buf, &size, nullptr, 0) != 0 || size == 0) {
        return {};
    }
    return buf;
#else
    const ssize_t len = ::readlink("/proc/self/exe", buf, sizeof(buf));
    if (len <= 0 || static_cast<std::size_t>(len) == sizeof(buf)) {
        return {};
    }
    return std::string(buf, static_cast<std::size_t>(len));
#endif
}

std::string expandHome(const std::string &path) {
    const char *home = std::getenv("HOME");
    if (home != nullptr && (path == "~" || path.compare(0, 2, "~/") == 0)) {
        return home + path.substr(1);
    }
    return path;
}

std::string defaultExportPath(const std::string &filename) {
    // The name comes from the server: never let it choose the directory.
    std::string name = sanitize(fs::path(filename).filename().string());
    if (name.empty() || name == "." || name == "..") {
        name = "mcprack.json";
    }
    const char *xdg = std::getenv("XDG_STATE_HOME");
    const std::string base = (xdg != nullptr && xdg[0] != '\0') ? xdg : expandHome("~/.local/state");
    return base + "/mcprack/" + name;
}

std::string writePrivateFile(const std::string &path, const std::string &content) {
    std::error_code ec;
    fs::path target = path;
    if (fs::is_symlink(target, ec)) {
        target = fs::weakly_canonical(target, ec);
        if (ec) {
            return ec.message();
        }
    }
    if (fs::is_directory(target, ec)) {
        return std::strerror(EISDIR);
    }
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return ec.message();
        }
    }
    std::string tmp = target.string() + ".XXXXXX";
    std::vector<char> name(tmp.begin(), tmp.end());
    name.push_back('\0');
    const int fd = ::mkstemp(name.data()); // created 0600
    if (fd < 0) {
        return std::strerror(errno);
    }
    std::size_t done = 0;
    int error = 0;
    while (done < content.size()) {
        const ssize_t n = ::write(fd, content.data() + done, content.size() - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            error = errno;
            break;
        }
        done += static_cast<std::size_t>(n);
    }
    if (error == 0 && ::fsync(fd) != 0) {
        error = errno;
    }
    if (::close(fd) != 0 && error == 0) {
        error = errno;
    }
    if (error == 0 && ::rename(name.data(), target.c_str()) != 0) {
        error = errno;
    }
    if (error != 0) {
        ::unlink(name.data());
        return std::strerror(error);
    }
    return {};
}

std::string makePrivateDirectories(const std::string &base, const std::string &directory) {
    std::error_code ec;
    const std::filesystem::path parent = std::filesystem::path(base).parent_path();
    std::filesystem::create_directories(parent.parent_path(), ec);
    // mcprack-tui, the kind and the instance are ours and private.
    for (const std::string &dir : {parent.string(), base, directory}) {
        if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
            return std::strerror(errno);
        }
        if (::chmod(dir.c_str(), 0700) != 0) {
            return std::strerror(errno);
        }
    }
    return {};
}

std::string newFileId(std::int64_t time) {
    std::random_device random;
    static const char *hex = "0123456789abcdef";
    std::string id = std::to_string(time) + "-";
    for (int i = 0; i < 8; ++i) {
        id += hex[random() % 16];
    }
    return id;
}

std::vector<std::string> checkedModels(const std::vector<nlohmann::json> &rows, const std::vector<std::size_t> &shown,
                                       const std::set<std::string> &unchecked) {
    std::vector<std::string> models;
    for (const std::size_t i : shown) {
        const std::string id = jsonToString(jsonAt(rows.at(i), "id"));
        if (!id.empty() && unchecked.count(id) == 0) {
            models.push_back(id);
        }
    }
    return models;
}

std::vector<GridCell> gridCells(int width, int height, int count, int minWidth, int minHeight) {
    const int maxColumns = width / minWidth;
    const int maxRows = height / minHeight;
    if (count <= 0 || maxColumns <= 0 || maxRows <= 0 || count > maxColumns * maxRows) {
        return {};
    }
    // About square, then as many columns as the height asks for.
    int columns = 1;
    while (columns * columns < count) {
        ++columns;
    }
    columns = std::min(std::max(columns, (count + maxRows - 1) / maxRows), maxColumns);
    const int rows = (count + columns - 1) / columns;
    std::vector<GridCell> cells;
    for (int row = 0; row < rows; ++row) {
        const int inRow = std::min(columns, count - row * columns);
        const int top = row * height / rows;
        for (int column = 0; column < inRow; ++column) {
            const int left = column * width / inRow;
            cells.push_back({left, top, (column + 1) * width / inRow - left, (row + 1) * height / rows - top});
        }
    }
    return cells;
}

} // namespace mcpracktui

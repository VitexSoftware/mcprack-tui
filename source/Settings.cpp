#include "mcpracktui/Settings.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include <curl/curl.h>

namespace mcpracktui {

namespace {

using Values = std::map<std::string, std::string>;

std::string stripQuotes(std::string v) {
    for (const char q : {'\'', '"'}) {
        while (!v.empty() && v.front() == q) {
            v.erase(0, 1);
        }
        while (!v.empty() && v.back() == q) {
            v.pop_back();
        }
    }
    return v;
}

std::string lineKey(const std::string &raw) {
    const std::string line = trim(raw);
    const auto eq = line.find('=');
    return (line.empty() || line[0] == '#' || eq == std::string::npos) ? std::string() : trim(line.substr(0, eq));
}

void readEnvFile(const std::string &path, Values &values) {
    std::ifstream in(path);
    std::string raw;
    while (std::getline(in, raw)) {
        const std::string key = lineKey(raw);
        if (!key.empty()) {
            values[key] = stripQuotes(trim(raw.substr(raw.find('=') + 1)));
        }
    }
}

std::string userConfigPath() {
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    const std::string base = (xdg != nullptr && xdg[0] != '\0') ? xdg : expandHome("~/.config");
    return base + "/mcprack/client.env";
}

struct UrlParts {
    bool ok = false;
    std::string scheme, host, port, user, query, fragment;
};

// libcurl's own parser, so that the host checked is the host connected to.
UrlParts parseUrl(const std::string &url) {
    UrlParts parts;
    CURLU *h = curl_url();
    if (h == nullptr) {
        return parts;
    }
    if (curl_url_set(h, CURLUPART_URL, url.c_str(), 0) == CURLUE_OK) {
        const auto get = [h](CURLUPart part) {
            char *value = nullptr;
            std::string out;
            if (curl_url_get(h, part, &value, 0) == CURLUE_OK && value != nullptr) {
                out = value;
            }
            curl_free(value);
            return out;
        };
        parts.ok = true;
        parts.scheme = get(CURLUPART_SCHEME);
        parts.host = get(CURLUPART_HOST);
        parts.port = get(CURLUPART_PORT);
        parts.user = get(CURLUPART_USER) + get(CURLUPART_PASSWORD);
        parts.query = get(CURLUPART_QUERY);
        parts.fragment = get(CURLUPART_FRAGMENT);
    }
    curl_url_cleanup(h);
    return parts;
}

bool isLoopback(std::string host) {
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return std::tolower(c); });
    return host == "localhost" || host == "127.0.0.1" || host == "[::1]" || host == "::1";
}

bool printable(const std::string &s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c > 0x20 && c < 0x7f; });
}

} // namespace

Settings loadSettings(const std::string &envFile) {
    Values values;
    Settings s;
    if (!envFile.empty()) {
        s.file = expandHome(envFile);
        s.explicitFile = true;
        readEnvFile(s.file, values);
    } else {
        s.file = userConfigPath();
        readEnvFile("/etc/mcprack/client.env", values);
        readEnvFile(s.file, values);
        for (const char *key : {"MCPRACK_URL", "MCPRACK_TOKEN", "MCPRACK_ALLOW_INSECURE"}) {
            const char *v = std::getenv(key);
            if (v != nullptr && !trim(v).empty()) {
                values[key] = trim(v);
            }
        }
    }
    s.url = values["MCPRACK_URL"];
    while (!s.url.empty() && s.url.back() == '/') {
        s.url.pop_back();
    }
    s.token = values["MCPRACK_TOKEN"];
    std::string flag = values["MCPRACK_ALLOW_INSECURE"];
    std::transform(flag.begin(), flag.end(), flag.begin(), [](unsigned char c) { return std::tolower(c); });
    s.allowInsecure = flag == "1" || flag == "true" || flag == "yes" || flag == "on";
    return s;
}

std::string validateSettings(const Settings &settings) {
    if (settings.url.empty() || settings.token.empty()) {
        return _("The mcprack URL and an API token are required.");
    }
    if (!printable(settings.token)) {
        return _("The API token contains invalid characters.");
    }
    const UrlParts parts = parseUrl(settings.url);
    if (!printable(settings.url) || !parts.ok || parts.host.empty() ||
        (parts.scheme != "https" && parts.scheme != "http") || !parts.user.empty() || !parts.query.empty() ||
        !parts.fragment.empty()) {
        return _("The mcprack URL must look like https://mcprack.example.com");
    }
    if (parts.scheme == "http" && !isLoopback(parts.host) && !settings.allowInsecure) {
        return _("Refusing to send the API token over plain http. Use https, or allow insecure http "
                 "(MCPRACK_ALLOW_INSECURE=1) on a trusted private network.");
    }
    return {};
}

std::string saveSettings(const Settings &settings) {
    const Values ours = {{"MCPRACK_URL", settings.url},
                         {"MCPRACK_TOKEN", settings.token},
                         {"MCPRACK_ALLOW_INSECURE", settings.allowInsecure ? "1" : ""}};
    std::ostringstream out;
    {
        std::ifstream in(settings.file);
        std::string raw;
        while (std::getline(in, raw)) {
            if (ours.count(lineKey(raw)) == 0) {
                out << raw << '\n';
            }
        }
    }
    for (const auto &item : ours) {
        if (!item.second.empty()) {
            out << item.first << '=' << item.second << '\n';
        }
    }
    return writePrivateFile(settings.file, out.str());
}

std::string instanceName(const std::string &url) {
    const UrlParts parts = parseUrl(url);
    return parts.port.empty() ? parts.host : parts.host + ":" + parts.port;
}

} // namespace mcpracktui

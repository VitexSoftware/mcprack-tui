#pragma once

#include <string>

namespace mcpracktui {

// Connection settings, shared with the mcprack-sync-* tools (mcprack-client):
// environment > ~/.config/mcprack/client.env > /etc/mcprack/client.env.
struct Settings {
    std::string url;
    std::string token;
    bool allowInsecure = false;
    std::string file; // where save() writes
    bool explicitFile = false; // --envfile was given

    bool complete() const { return !url.empty() && !token.empty(); }
};

// An explicit `envFile` is the only source: mixing it with the environment
// could send the token of one instance to another.
Settings loadSettings(const std::string &envFile);

// Empty = usable; otherwise the reason (translated).
std::string validateSettings(const Settings &settings);

// Replaces our keys, keeps every other line. Empty = success.
std::string saveSettings(const Settings &settings);

// "host[:port]" for the status line.
std::string instanceName(const std::string &url);

} // namespace mcpracktui

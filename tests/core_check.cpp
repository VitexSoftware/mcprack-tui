// Usage: core-check            offline checks
//        core-check BASE_URL   checks against tests/run_api_check.py
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Fields.h"
#include "mcpracktui/Util.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

#include <sys/stat.h>

using namespace mcpracktui;
using nlohmann::json;

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            ++failures;                                                                                                \
            std::cerr << __FILE__ << ':' << __LINE__ << ": " #cond << '\n';                                            \
        }                                                                                                              \
    } while (0)

std::string slurp(const std::string &path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

Settings make(const std::string &url, bool insecure = false) {
    Settings s;
    s.url = url;
    s.token = "mcr_test";
    s.allowInsecure = insecure;
    return s;
}

void checkSettings() {
    CHECK(validateSettings(make("https://mcprack.example.com")).empty());
    CHECK(validateSettings(make("http://127.0.0.1:5000")).empty());
    CHECK(validateSettings(make("http://[::1]:5000")).empty());
    CHECK(!validateSettings(make("http://10.0.0.1")).empty());
    CHECK(validateSettings(make("http://10.0.0.1", true)).empty());
    CHECK(!validateSettings(make("http://localhost.example.com")).empty());
    CHECK(!validateSettings(make("http://127.0.0.1@example.com")).empty());
    CHECK(!validateSettings(make("ftp://example.com")).empty());
    CHECK(!validateSettings(make("https://example.com/?a=b")).empty());
    CHECK(!validateSettings(make("example.com")).empty());
    Settings bad = make("https://example.com");
    bad.token = "a\r\nX-Evil: 1";
    CHECK(!validateSettings(bad).empty());
    CHECK(instanceName("https://mcprack.example.com:8443/x") == "mcprack.example.com:8443");

    char tmpl[] = "/tmp/mcprack-tui-check-XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    ::setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
    ::unsetenv("MCPRACK_URL");
    ::unsetenv("MCPRACK_TOKEN");
    ::unsetenv("MCPRACK_ALLOW_INSECURE");
    std::filesystem::create_directories(dir + "/mcprack");
    const std::string file = dir + "/mcprack/client.env";
    std::ofstream(file) << "# note\nMCPRACK_URL=https://old.example.com/\nMCPRACK_TOKEN='old'\n"
                           "MCPRACK_TRUSTED_ORIGINS=https://x.example.com\n";
    Settings s = loadSettings("");
    CHECK(s.url == "https://old.example.com");
    CHECK(s.token == "old");
    s.url = "https://new.example.com";
    s.token = "new";
    CHECK(saveSettings(s).empty());
    const std::string text = slurp(file);
    CHECK(text.find("# note") != std::string::npos);
    CHECK(text.find("MCPRACK_TRUSTED_ORIGINS=https://x.example.com") != std::string::npos);
    CHECK(text.find("old") == std::string::npos);
    struct stat st {};
    CHECK(::stat(file.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);

    // The environment wins over the user file, but never mixes with --envfile.
    ::setenv("MCPRACK_TOKEN", "env-token", 1);
    CHECK(loadSettings("").token == "env-token");
    std::ofstream(dir + "/other.env") << "MCPRACK_URL=https://other.example.com\n";
    const Settings other = loadSettings(dir + "/other.env");
    CHECK(other.url == "https://other.example.com" && other.token.empty() && !other.complete());
    ::unsetenv("MCPRACK_TOKEN");

    // Writing through a symlink keeps the symlink.
    std::filesystem::create_symlink(file, dir + "/link.env");
    CHECK(writePrivateFile(dir + "/link.env", "x").empty());
    CHECK(std::filesystem::is_symlink(dir + "/link.env") && slurp(file) == "x");
    CHECK(!writePrivateFile(dir, "x").empty());
    std::filesystem::remove_all(dir);
}

void checkUtil() {
    CHECK(expandPath("/a/{id}/b/{name}", {{"id", 7}, {"name", "x/y z"}}) == "/a/7/b/x%2Fy%20z");
    CHECK(sanitize("a\x1b[31m\nb") == "a [31m b");
    CHECK(sanitize("\xC2\x9B" "31m") == " 31m");
    CHECK(sanitize("P\xC5\x99\xC3\xADli\xC5\xA1") == "P\xC5\x99\xC3\xADli\xC5\xA1");
    CHECK(jsonToString(jsonAt({{"p", {{"input", 0.15}}}}, "/p/input")) == "0.15");
    CHECK(jsonAt({{"p", 1}}, "/p/input").is_null());
    CHECK(defaultExportPath("../../etc/passwd").find("/mcprack/passwd") != std::string::npos);

    const std::string token = "eyJ1IjoxfQ.abcdefghijklmnop";
    const json config = {{"mcpServers",
                          {{"a", {{"url", "https://h.example.com/proxy/mcp/aggregate/" + token}}},
                           {"b", {{"url", "https://h.example.com/proxy/mcp/" + token + "/12"}}},
                           {"c", {{"headers", {{"Authorization", "Bearer ${MCPRACK_TOKEN}"}, {"X-Key", "short"}}}}}}}};
    const std::string masked = maskSecrets(config).dump();
    CHECK(masked.find(token) == std::string::npos);
    CHECK(masked.find("https://h.example.com/proxy/mcp/aggregate/***") != std::string::npos);
    CHECK(masked.find("/proxy/mcp/***/12") != std::string::npos);
    CHECK(masked.find("${MCPRACK_TOKEN}") != std::string::npos);
    CHECK(masked.find("short") == std::string::npos);
}

void checkFields() {
    const std::vector<FieldDef> fields = {
        {"name", "Name", FieldType::Text, "", true, false, "", {}, ""},
        {"on", "On", FieldType::Bool, "true", false, false, "", {}, ""},
        {"n", "N", FieldType::Int, "", false, false, "", {}, ""},
        {"f", "F", FieldType::Float, "", false, false, "", {}, "/deep/f"},
        {"args", "Args", FieldType::Json, "", false, false, "", {}, ""},
        {"scopes", "Scopes", FieldType::List, "", false, false, "", {}, ""},
        {"pw", "Password", FieldType::Text, "", false, true, "", {}, ""},
    };
    json body;
    auto v = initialValues(fields, true, {});
    CHECK(!buildBody(fields, v, v, true, body).empty()); // name is required
    auto w = v;
    w["name"] = "x";
    w["n"] = "5";
    w["scopes"] = "a, b,";
    CHECK(buildBody(fields, v, w, true, body).empty());
    CHECK(body == json({{"name", "x"}, {"on", true}, {"n", 5}, {"scopes", {"a", "b"}}}));

    const json row = {{"name", "x"}, {"on", true}, {"n", 5}, {"deep", {{"f", 1.5}}}, {"args", {"a b"}}, {"pw", "leak"}};
    v = initialValues(fields, false, row);
    CHECK(v["f"] == "1.5" && v["args"] == "[\"a b\"]" && v["pw"].empty());
    CHECK(buildBody(fields, v, v, false, body).empty() && body.empty()); // nothing changed, nothing sent
    w = v;
    w["n"] = "";
    w["on"] = "false";
    w["f"] = "2.25";
    CHECK(buildBody(fields, v, w, false, body).empty());
    CHECK(body == json({{"n", nullptr}, {"on", false}, {"f", 2.25}}));
    for (const auto &bad : std::vector<std::pair<std::string, std::string>>{
             {"n", "5x"}, {"f", "1,5"}, {"args", "[oops"}, {"n", "99999999999999999999"}}) {
        w = v;
        w[bad.first] = bad.second;
        CHECK(!buildBody(fields, v, w, false, body).empty());
    }
}

void checkApi(const std::string &base) {
    ApiClient client;
    client.configure(make(base));
    client.setTimeouts(1000, 700);
    std::string seen;
    client.setRequestObserver([&](const std::string &s) { seen += s + "\n"; });

    auto r = client.get("/me");
    CHECK(r.ok && jsonToString(jsonAt(r.data, "username")) == "alice");
    r = client.request({"GET", "/health", nullptr, true});
    CHECK(!r.ok && r.status == 503 && jsonToString(jsonAt(r.data, "status")) == "degraded");
    CHECK(jsonAt(r.data, "had_token") == json(false));

    r = client.fetchAll("/paged");
    CHECK(r.ok && r.data.size() == 5 && r.data[4] == 4);
    r = client.fetchAll("/paged-broken");
    CHECK(!r.ok && r.data.is_null());

    for (const int status : {400, 401, 403, 404, 409, 429, 500}) {
        r = client.get("/status/" + std::to_string(status));
        CHECK(!r.ok && r.status == status && r.code == "some_code");
        CHECK(r.error.find("reason text") != std::string::npos);
        CHECK(r.error.find('\x1b') == std::string::npos);
    }
    r = client.get("/status/429");
    CHECK(r.error.find("17") != std::string::npos);
    r = client.get("/html-error");
    CHECK(!r.ok && r.status == 502 && !r.error.empty());
    r = client.get("/html");
    CHECK(!r.ok && r.code == "invalid_json");
    r = client.get("/redirect");
    CHECK(!r.ok && r.code == "redirect");

    r = client.request({"DELETE", "/echo", nullptr, false});
    CHECK(r.ok && jsonAt(r.data, "method") == json("DELETE") && jsonAt(r.data, "body") == json(""));
    r = client.request({"PATCH", "/echo", {{"a", "ř"}}, false});
    CHECK(r.ok && jsonAt(r.data, "method") == json("PATCH"));
    CHECK(json::parse(jsonToString(jsonAt(r.data, "body"))) == json({{"a", "ř"}}));
    r = client.request({"POST", "/echo", nullptr, false});
    CHECK(r.ok && jsonAt(r.data, "body") == json("{}"));
    r = client.request({"DELETE", "/no-content", nullptr, false});
    CHECK(r.ok && r.status == 204 && r.data.is_null());
    // An identifier made of dots must not climb to another endpoint.
    r = client.get("/models/..");
    CHECK(jsonToString(jsonAt(r.data, "path")) == "/api/v1/models/..");

    r = client.get("/slow");
    CHECK(!r.ok && r.code == "timeout");
    r = client.request({"POST", "/slow", nullptr, false});
    CHECK(!r.ok && r.error.find('\n') != std::string::npos); // warns that it may have happened

    CHECK(seen.find("mcr_test") == std::string::npos);

    ApiClient refused;
    refused.configure(make("http://203.0.113.1"));
    r = refused.get("/me");
    CHECK(!r.ok && r.status == 0 && r.code == "not_configured");

    // Queue: answers in order, callbacks may enqueue, pump() never blocks.
    AsyncApiQueue queue;
    std::string order;
    queue.enqueue(client, {"GET", "/slow", nullptr, false}, [&](const ApiResponse &a) {
        order += a.ok ? "?" : "1";
        queue.enqueue(client, {"GET", "/me", nullptr, false}, [&](const ApiResponse &b) { order += b.ok ? "3" : "?"; });
    });
    queue.enqueue(client, {"GET", "/me", nullptr, false}, [&](const ApiResponse &a) { order += a.ok ? "2" : "?"; });
    queue.enqueue(refused, {"GET", "/me", nullptr, false}, [&](const ApiResponse &a) { order += a.ok ? "?" : "x"; });
    const auto start = std::chrono::steady_clock::now();
    auto longest = std::chrono::steady_clock::duration::zero();
    while (queue.busy() && std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
        const auto t = std::chrono::steady_clock::now();
        queue.pump();
        longest = std::max(longest, std::chrono::steady_clock::now() - t);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(order == "12x3");
    CHECK(longest < std::chrono::milliseconds(300));

    // Destroying a queue with a running request is safe.
    AsyncApiQueue dropped;
    dropped.enqueue(client, {"GET", "/slow", nullptr, false}, nullptr);
    dropped.pump();
}

} // namespace

int main(int argc, char **argv) {
    if (argc > 1) {
        checkApi(argv[1]);
    } else {
        checkSettings();
        checkUtil();
        checkFields();
    }
    std::cout << (failures == 0 ? "OK" : "FAILED") << '\n';
    return failures == 0 ? 0 : 1;
}

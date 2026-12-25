// Usage: core-check            offline checks
//        core-check BASE_URL   checks against tests/run_api_check.py
#include "mcpracktui/Markdown.h"
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Caterpillar.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/Comparison.h"
#include "mcpracktui/Fields.h"
#include "mcpracktui/Paste.h"
#include "mcpracktui/Results.h"
#include "mcpracktui/AgentTools.h"
#include "mcpracktui/SyncTools.h"
#include "mcpracktui/Util.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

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

void checkModelSelection() {
    const std::vector<nlohmann::json> rows{{{"id", "a"}}, {{"id", "b"}}, {{"name", "no id"}}, {{"id", "c"}}};
    CHECK(checkedModels(rows, {0, 1, 2, 3}, {}) == (std::vector<std::string>{"a", "b", "c"}));
    CHECK(checkedModels(rows, {3, 0}, {}) == (std::vector<std::string>{"c", "a"}));
    CHECK(checkedModels(rows, {0, 1}, {"b", "c"}) == std::vector<std::string>{"a"});
    CHECK(checkedModels(rows, {}, {}).empty());

    CHECK(gridCells(80, 24, 0).empty());
    CHECK(gridCells(15, 24, 1).empty());
    CHECK(gridCells(80, 12, 11).empty()); // 5 x 2 is all that fits
    for (int count = 1; count <= 10; ++count) {
        const auto cells = gridCells(80, 12, count);
        CHECK(cells.size() == static_cast<std::size_t>(count));
        int covered = 0;
        for (const auto &c : cells) {
            CHECK(c.width >= 16 && c.height >= 6);
            CHECK(c.x >= 0 && c.y >= 0 && c.x + c.width <= 80 && c.y + c.height <= 12);
            covered += c.width * c.height;
            for (const auto &other : cells) {
                CHECK(&c == &other || c.x + c.width <= other.x || other.x + other.width <= c.x ||
                      c.y + c.height <= other.y || other.y + other.height <= c.y);
            }
        }
        CHECK(count == 1 || covered == 80 * 12);
    }
}

void checkUtil() {
    CHECK(expandPath("/a/{id}/b/{name}", {{"id", 7}, {"name", "x/y z"}}) == "/a/7/b/x%2Fy%20z");
    CHECK(sanitize("a\x1b[31m\nb") == "a [31m b");
    CHECK(sanitize("\xC2\x9B" "31m") == " 31m");
    CHECK(showHidden("a\xE2\x80\xAE" "b\xE2\x80\x8B") == "a<U+202E>b<U+200B>");
    CHECK(showHidden("\xE2\x81\xA6\xEF\xBB\xBF") == "<U+2066><U+FEFF>");
    CHECK(showHidden("P\xC5\x99\xC3\xAD \xE2\x80\x93 \xF0\x9F\x98\x80") ==
          "P\xC5\x99\xC3\xAD \xE2\x80\x93 \xF0\x9F\x98\x80");
    CHECK(showHidden("\xE2\x80") == "\xE2\x80"); // cut off
    const nlohmann::json meta = {{"fs__read", {{"server", "fs"}, {"tool_name", "read"}, {"destructive", false}}},
                                 {"fs__rm", {{"server", "fs"}, {"tool_name", "rm"}, {"destructive", true}}}};
    CHECK(toolInfo(meta, "fs__read").is_object());
    CHECK(toolInfo(meta, "/~2").is_null());       // would throw as a JSON pointer
    CHECK(toolInfo(meta, "/fs__read").is_null()); // must not reach fs__read
    CHECK(!toolGrantKey(toolInfo(meta, "fs__read"), "fs__read").empty());
    CHECK(toolGrantKey(toolInfo(meta, "fs__rm"), "fs__rm").empty());
    CHECK(toolGrantKey(toolInfo(meta, "unknown"), "unknown").empty());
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

    // A request which never left (here the TLS handshake fails) does not warn.
    ApiClient unconnected;
    unconnected.configure(make("https" + base.substr(4)));
    unconnected.setTimeouts(500, 700);
    r = unconnected.request({"POST", "/me", nullptr, false});
    CHECK(!r.ok && r.status == 0 && !r.error.empty() && r.error.find('\n') == std::string::npos);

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

ApiRequest chatRequest(const std::string &model, ChatStream &stream) {
    ApiRequest request{"POST", "/chat/completions", {{"model", model}, {"stream", true}}, false};
    request.llm = true;
    request.onData = [&stream](const std::string &piece) { stream.feed(piece); };
    return request;
}

void checkStreaming(const std::string &base) {
    ApiClient client;
    client.configure(make(base));
    client.setTimeouts(1000, 700);
    std::string seen;
    client.setRequestObserver([&](const std::string &s) { seen += s + "\n"; });

    // Two streams run at once, both longer than the total timeout.
    AsyncApiQueue one, two;
    ChatStream a, b;
    ApiResponse ra, rb;
    one.enqueue(client, chatRequest("first", a), [&](const ApiResponse &r) { ra = r; });
    two.enqueue(client, chatRequest("second", b), [&](const ApiResponse &r) { rb = r; });
    bool together = false;
    const auto start = std::chrono::steady_clock::now();
    while ((one.busy() || two.busy()) && std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
        one.pump(false);
        two.pump(false);
        together |= !a.content().empty() && !b.content().empty() && !a.finished() && !b.finished();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(together);
    CHECK(ra.ok && a.finished() && a.content() == "Ahoj first first first ");
    CHECK(rb.ok && b.finished() && b.content() == "Ahoj second second second ");
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(2200));

    const auto run = [&](const std::string &model, ChatStream &stream) {
        AsyncApiQueue queue;
        ApiResponse response;
        queue.enqueue(client, chatRequest(model, stream), [&](const ApiResponse &r) { response = r; });
        const auto began = std::chrono::steady_clock::now();
        while (queue.busy() && std::chrono::steady_clock::now() - began < std::chrono::seconds(10)) {
            queue.pump();
        }
        return response;
    };
    for (const std::string model : {"denied", "missing"}) {
        ChatStream stream;
        const ApiResponse r = run(model, stream);
        CHECK(!r.ok && r.status == (model == "denied" ? 403 : 404) && r.code == model);
        CHECK(r.error.find("model " + model) != std::string::npos);
        CHECK(stream.content().empty());
    }
    ChatStream cut;
    run("dropped", cut);
    CHECK(cut.content() == "Ahoj " && !cut.finished());

    // cancel() drops the running and the waiting request without callbacks.
    AsyncApiQueue queue;
    ChatStream stopped;
    bool called = false;
    queue.enqueue(client, chatRequest("stopped", stopped), [&](const ApiResponse &) { called = true; });
    queue.enqueue(client, {"GET", "/me", nullptr, false}, [&](const ApiResponse &) { called = true; });
    const auto began = std::chrono::steady_clock::now();
    while (stopped.content().empty() && std::chrono::steady_clock::now() - began < std::chrono::seconds(10)) {
        queue.pump();
    }
    queue.cancel();
    CHECK(!queue.busy() && !called && stopped.content() == "Ahoj ");
    ApiResponse after;
    queue.enqueue(client, {"GET", "/me", nullptr, false}, [&](const ApiResponse &r) { after = r; });
    while (queue.busy()) {
        queue.pump();
    }
    CHECK(after.ok); // the queue is usable again

    CHECK(seen.find("mcr_test") == std::string::npos);
}

void checkChatStream() {
    const std::string body = ": comment\r\n\r\n"
                             "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"hmm\"}}]}\r\n\r\n"
                             "data: {\"choices\":[{\"delta\":{\"content\":\"žlutý \"}}]}\n\n"
                             "data:{\"choices\":[{\"delta\":{\"content\":\"kůň\"},\"finish_reason\":\"length\"}]}\n\n"
                             "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":7,\"completion_tokens\":9}}\n\n"
                             "data: [DONE]\n\n";
    // Split at every byte, including inside a UTF-8 character.
    for (std::size_t cut = 0; cut <= body.size(); ++cut) {
        ChatStream stream;
        stream.feed(body.substr(0, cut));
        stream.feed(body.substr(cut));
        if (stream.content() != "žlutý kůň" || !stream.finished() || stream.finishReason() != "length" ||
            stream.promptTokens() != 7 || stream.completionTokens() != 9 || !stream.error().empty()) {
            std::cerr << "cut at " << cut << '\n';
            CHECK(false);
            break;
        }
    }
    ChatStream thinking;
    thinking.feed("data: {\"choices\":[{\"delta\":{\"reasoning\":\"x\"}}]}\n");
    CHECK(thinking.reasoning() && thinking.content().empty() && !thinking.finished());
    CHECK(thinking.promptTokens() == -1);

    ChatStream failed;
    failed.feed("data: {\"error\":{\"message\":\"backend gone\"}}\n");
    CHECK(failed.error() == "backend gone");
    CHECK(!failed.finished());

    ChatStream dropped; // no finish_reason and no [DONE]
    dropped.feed("data: {\"choices\":[{\"delta\":{\"content\":\"half\"}}]}\ndata: not json\ndata: {\"cho");
    CHECK(dropped.content() == "half" && !dropped.finished());
}

void checkChatStore(const std::filesystem::path &dir) {
    CHECK(chatTitle("  first\nsecond ").find('\n') == std::string::npos);
    std::string accents;
    for (int i = 0; i < 80; ++i) {
        accents += "ž";
    }
    CHECK(chatTitle(accents).size() == 60 + 3); // not cut inside a character

    std::vector<ChatMessage> messages{{"user", std::string(300, 'a')},
                                      {"assistant", std::string(300, 'b')},
                                      {"user", "next"},
                                      {"assistant", ""},
                                      {"user", "last"}};
    CHECK(requestMessages(messages, 0).omitted == 0);
    CHECK(requestMessages(messages, 0).messages.size() == 4); // the empty answer is left out
    const ChatContext trimmed = requestMessages(messages, 50);
    CHECK(trimmed.omitted == 2);
    CHECK(trimmed.messages.front()["content"] == "next");
    CHECK(requestMessages(messages, 1).messages.back()["content"] == "last");

    const std::string base = (dir / "data" / "mcprack-tui" / "chats").string();
    const ChatStore store("https://one.example", base);
    Conversation c;
    c.title = "Title";
    c.model = "m";
    c.messages = {{"user", "q"}, {"assistant", "half", true, 1234}};
    c.messages[0].time = 1700000000;
    c.messages[1].firstTextMs = 56;
    CHECK(estimateTokens(c.messages, 0, false) == 9 && estimateTokens(c.messages, 1, false) == 5);
    CHECK(estimateTokens(c.messages, 2, false) == 0);
    CHECK(store.save(c).empty());
    CHECK(!c.id.empty() && c.created > 0);

    Conversation back;
    CHECK(store.load(c.id, back));
    CHECK(back.messages.size() == 2 && back.messages[0].waitMs == -1 && back.messages[1].waitMs == 1234);
    CHECK(back.messages.size() == 2 && back.messages[0].time == 1700000000 && back.messages[1].time == 0);
    CHECK(back.messages.size() == 2 && back.messages[1].firstTextMs == 56 && back.messages[0].firstTextMs == -1);
    CHECK(formatClock(1700000000).size() == 19 && formatClock(std::time(nullptr)).size() == 8);
    CHECK(formatSeconds(1234) == "1.2 s" && formatSeconds(-1).empty());
    CHECK(back.title == "Title" && back.model == "m" && back.messages.size() == 2);
    CHECK(back.messages.size() == 2 && back.messages[1].interrupted && !back.messages[0].interrupted);

    const auto mode = [](const std::filesystem::path &p) {
        struct stat st {};
        return ::stat(p.c_str(), &st) == 0 ? static_cast<int>(st.st_mode & 0777) : -1;
    };
    std::filesystem::path instance;
    for (const auto &entry : std::filesystem::directory_iterator(base)) {
        instance = entry.path();
    }
    CHECK(mode(std::filesystem::path(base).parent_path()) == 0700);
    CHECK(mode(base) == 0700);
    CHECK(mode(instance) == 0700);
    CHECK(mode(instance / (c.id + ".json")) == 0600);

    std::ofstream(instance / "abc.json") << "{broken";
    std::ofstream(instance / "abd.json") << "{\"messages\":[{\"role\":\"system\",\"content\":\"x\"}]}";
    CHECK(store.list().size() == 1);
    CHECK(ChatStore("https://two.example", base).list().empty());

    Conversation outside = c;
    outside.id = "../x";
    CHECK(!store.save(outside).empty());
    CHECK(!store.load("../x", back));
    CHECK(store.remove(c.id).empty());
    CHECK(store.list().empty());
}

// A conversation with a group: calls and results are kept, sent and saved.
void checkToolHistory(const std::filesystem::path &dir) {
    const auto call = [](const char *id) {
        return nlohmann::json{{"id", id}, {"type", "function"}, {"function", {{"name", "fs_read"}, {"arguments", "{}"}}}};
    };
    ChatMessage asking{"assistant", ""};
    asking.toolCalls = nlohmann::json::array({call("a"), call("b")});
    ChatMessage result{"tool", "file text"};
    result.callId = "a";
    result.toolName = "files: read {}";
    const std::vector<ChatMessage> messages{{"user", "q"}, asking, result, {"assistant", "answer"}, {"user", "next"}};

    const auto sent = requestMessages(messages, 0, true).messages;
    CHECK(sent.size() == 6); // the call without a result got one
    CHECK(sent[1]["tool_calls"].size() == 2);
    CHECK(sent[2]["role"] == "tool" && sent[2]["tool_call_id"] == "a" && sent[2]["content"] == "file text");
    CHECK(sent[3]["tool_call_id"] == "b" && !sent[3]["content"].get<std::string>().empty());
    const auto plain = requestMessages(messages, 0).messages; // group switched off
    CHECK(plain.size() == 3 && plain[1]["content"] == "answer" && !plain[1].contains("tool_calls"));
    CHECK(requestMessages(messages, 1, true).messages.size() == 1); // never a result without its call

    std::vector<ChatMessage> many;
    for (int i = 0; i < 150; ++i) {
        many.push_back({"user", "q"});
        many.push_back({"assistant", "a"});
    }
    many.push_back({"user", "last"});
    CHECK(requestMessages(many, 0, true).messages.size() <= 200);
    CHECK(requestMessages(many, 0).messages.size() == 301);

    const ChatStore store("https://tools.example", (dir / "tools").string());
    Conversation c;
    c.messages = messages;
    c.group = {"7", "Files", {"filesystem"}, 1};
    CHECK(store.save(c).empty());
    Conversation back;
    CHECK(store.load(c.id, back));
    CHECK(back.group.id == "7" && back.group.name == "Files" && back.group.unavailable == 1);
    CHECK(back.group.serverNames.size() == 1);
    CHECK(back.messages.size() == 5 && back.messages[1].toolCalls.size() == 2);
    CHECK(back.messages[2].callId == "a" && back.messages[2].toolName == "files: read {}");
}

void script(const std::filesystem::path &file, const std::string &body, bool executable = true) {
    std::ofstream(file) << "#!/bin/sh\n" << body << "\n";
    ::chmod(file.c_str(), executable ? 0755 : 0644);
}

// Runs a fake tool to its end; `stopAfter` asks it to stop.
void finishTool(SyncProcess &process, std::chrono::milliseconds stopAfter = std::chrono::seconds(30)) {
    const auto began = std::chrono::steady_clock::now();
    bool asked = false;
    while (process.running() && std::chrono::steady_clock::now() - began < std::chrono::seconds(10)) {
        process.poll();
        if (!asked && std::chrono::steady_clock::now() - began > stopAfter) {
            asked = true;
            process.stop();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void checkSync(const std::filesystem::path &dir) {
    namespace fs = std::filesystem;
    const fs::path one = dir / "one", two = dir / "two";
    fs::create_directories(one);
    fs::create_directories(two);
    CHECK(findSyncTools("").empty());
    CHECK(findSyncTools(one.string()).empty());

    script(one / "mcprack-sync-cline", "exit 0");
    script(two / "mcprack-sync-cline", "exit 1");
    script(two / "mcprack-sync-claude", "exit 0");
    script(two / "mcprack-sync-newthing", "exit 0");
    script(two / "mcprack-sync-hermes", "exit 0", false);
    fs::create_directories(two / "mcprack-sync-omp");
    const auto tools = findSyncTools("relative::" + one.string() + ":" + two.string() + ":/nonexistent");
    CHECK(tools.size() == 4);
    if (tools.size() == 4) {
        CHECK(tools[0].label == "Claude Desktop" && tools[0].args == std::vector<std::string>{"sync"});
        CHECK(tools[1].label == "Claude Code" &&
              tools[1].args == (std::vector<std::string>{"--claude-code", "sync"}));
        CHECK(tools[2].path == (one / "mcprack-sync-cline").string());
        CHECK(tools[3].label == "newthing");
    }
    const fs::path three = dir / "three";
    fs::create_directories(three);
    script(three / "mcprack-sync-codex", "exit 0");
    const auto codex = findSyncTools(three.string());
    CHECK(codex.size() == 1 && codex[0].label == "Codex" && codex[0].args == std::vector<std::string>{"sync"});
    const fs::path cwd = fs::current_path();
    fs::current_path(dir);
    CHECK(findSyncTools("one:two").empty()); // never from a relative entry
    fs::current_path(cwd);

    std::string letters;
    for (const auto &label : withHotKeys({"Cline", "Claude Code", "Cursor", "C", "C"})) {
        const auto at = label.find('~');
        if (at != std::string::npos) {
            CHECK(label.size() > at + 2 && label[at + 2] == '~');
            const char letter = static_cast<char>(std::tolower(static_cast<unsigned char>(label[at + 1])));
            CHECK(letters.find(letter) == std::string::npos);
            letters += letter;
        }
    }
    CHECK(letters.size() >= 3);

    const SyncProcess::Environment env{"https://mcp.example", "mcr_secret", false};
    const auto tool = [&dir](const std::string &body) {
        script(dir / "fake", body);
        return SyncTool{"fake", (dir / "fake").string(), "Fake", {"sync"}};
    };
    {
        SyncProcess p;
        CHECK(p.start(tool("echo \"$1 $MCPRACK_URL $MCPRACK_ALLOW_INSECURE $MCPRACK_TOKEN\"; read x || echo eof >&2"),
                      env)
                  .empty());
        finishTool(p);
        CHECK(p.exitCode() == 0);
        CHECK(p.output() == "sync https://mcp.example 0 ***\neof\n");
    }
    {
        SyncProcess p;
        CHECK(p.start(tool("echo refused; exit 3"), env).empty());
        finishTool(p);
        CHECK(p.exitCode() == 3 && p.output() == "refused\n");
    }
    {
        SyncProcess p;
        CHECK(p.start(tool("i=0; while [ $i -lt 5000 ]; do echo 0123456789012345678901234567890123456789; "
                           "i=$((i+1)); done; echo last"),
                      env)
                  .empty());
        finishTool(p);
        CHECK(p.exitCode() == 0 && p.truncated() && p.output().size() <= 65536);
        CHECK(p.output().find("last\n") != std::string::npos);
    }
    for (const std::string body : {"sleep 30", "trap '' TERM; sleep 30"}) {
        SyncProcess p;
        CHECK(p.start(tool(body), env).empty());
        const auto began = std::chrono::steady_clock::now();
        finishTool(p, std::chrono::milliseconds(200));
        CHECK(!p.running() && p.exitCode() >= 128);
        CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(6));
    }
    {
        SyncProcess p;
        CHECK(!p.start(SyncTool{"gone", (dir / "gone").string(), "Gone", {"sync"}}, env).empty());
        CHECK(!p.running());
    }
}

void checkAgents(const std::filesystem::path &dir) {
    const auto bin = dir / "agents";
    std::filesystem::create_directory(bin);
    const auto out = dir / "agent.env";
    {
        std::ofstream(bin / "hermes") << "#!/bin/sh\n{ echo \"$SHELL\"; env; } > '" << out.string() << "'\n";
        std::ofstream(bin / "cline") << "not executable\n";
        std::ofstream(bin / "other") << "#!/bin/sh\n";
    }
    std::filesystem::permissions(bin / "hermes", std::filesystem::perms::owner_all);
    std::filesystem::permissions(bin / "other", std::filesystem::perms::owner_all);
    CHECK(findAgents("").empty());
    CHECK(findAgents("agents").empty()); // never from a relative entry
    const auto agents = findAgents("/nonexistent:" + bin.string());
    CHECK(agents.size() == 1 && agents[0].name == "hermes" && agents[0].label == "Hermes");
    std::ofstream(bin / "codex") << "#!/bin/sh\n";
    std::filesystem::permissions(bin / "codex", std::filesystem::perms::owner_all);
    const auto both = findAgents(bin.string());
    CHECK(both.size() == 2 && both[1].name == "codex" && both[1].label == "Codex");
    std::ofstream(bin / "vibe") << "#!/bin/sh\n";
    std::filesystem::permissions(bin / "vibe", std::filesystem::perms::owner_all);
    const auto three = findAgents(bin.string());
    CHECK(three.size() == 3 && three[2].name == "vibe" && three[2].label == "Mistral Vibe");
    std::ofstream(bin / "copilot") << "#!/bin/sh\n";
    std::filesystem::permissions(bin / "copilot", std::filesystem::perms::owner_all);
    const auto four = findAgents(bin.string());
    CHECK(four.size() == 4 && four[3].name == "copilot" && four[3].label == "GitHub Copilot");

    const pid_t child = ::fork();
    CHECK(child >= 0);
    if (child == 0) {
        ::setenv(kAgentVariable, (bin / "hermes").c_str(), 1);
        ::setenv(kAgentShellVariable, "/bin/users-shell", 1);
        ::setenv("SHELL", "/proc/self/exe", 1);
        ::setenv("MCPRACK_TOKEN", "mcr_secret", 1);
        runAgentLauncher();
        ::_exit(1); // it did not exec
    }
    int status = 0;
    CHECK(::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::ifstream in(out);
    const std::string env((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(env.rfind("/bin/users-shell\n", 0) == 0);
    CHECK(env.find("MCPRACK_TOKEN") == std::string::npos);
    CHECK(env.find("MCPRACK_TUI_") == std::string::npos);
}

void checkAgentPreparation() {
    const std::vector<SyncTool> tools = {{"claude", "/c", "Claude Desktop", {"sync"}},
                                         {"claude", "/c", "Claude Code", {"--claude-code", "sync"}},
                                         {"cline", "/l", "Cline", {"sync"}},
                                         {"vibe", "/v", "Vibe", {"sync"}}};
    const Agent cline{"cline", "/bin/cline", "Cline"};
    const Agent claude{"claude", "/bin/claude", "Claude Code"};
    const Agent hermes{"hermes", "/bin/hermes", "Hermes"};
    CHECK(syncToolFor(cline, tools) == &tools[2]);
    CHECK(syncToolFor(claude, tools) == &tools[1]);
    CHECK(syncToolFor(claude, {tools[0]}) == nullptr);
    CHECK(syncToolFor(hermes, tools) == nullptr);
    const Agent vibe{"vibe", "/bin/vibe", "Mistral Vibe"};
    CHECK(syncToolFor(vibe, tools) == &tools[3]);

    const auto me = [](const char *auth, nlohmann::json ok) {
        return nlohmann::json{{"relay", {{"auth", auth}, {"token_ok", std::move(ok)}}}};
    };
    CHECK(relayRefuses(cline, me("bearer", false)));
    CHECK(!relayRefuses(cline, me("bearer", true)));
    CHECK(!relayRefuses(cline, me("bearer", nullptr)));
    CHECK(!relayRefuses(cline, me("url", false)));
    CHECK(relayRefuses(hermes, me("url", false)));
    CHECK(relayRefuses(vibe, me("bearer", false)));
    CHECK(!relayRefuses(vibe, me("url", false)));
    CHECK(!relayRefuses(claude, me("bearer", false)));
    CHECK(!relayRefuses(cline, {{"relay", nullptr}}));
    CHECK(!relayRefuses(cline, nlohmann::json::object()));
    CHECK(!relayRefuses(cline, nullptr));
}

void checkPaste() {
    PasteMode mode;
    CHECK(!mode.enabled());
    // The sequence arrives in pieces.
    mode.feed("abc\x1b[?20", 8);
    mode.feed("04h", 3);
    CHECK(mode.enabled());
    mode.feed("\x1b[?2004l", 8);
    CHECK(!mode.enabled());
    mode.feed("\x1b[?2004h", 8);
    mode.feed("\x1b" "c", 2); // terminal reset
    CHECK(!mode.enabled());

    CHECK(pasteBytes("a\nř\tb", true) == "\x1b[200~a\rř\tb\x1b[201~");
    CHECK(pasteBytes("a\r\nb", true) == "\x1b[200~a\rb\x1b[201~");
    CHECK(pasteBytes("a\nb\tc", false) == "a b c");
    // The text cannot end the paste or send control keys.
    CHECK(pasteBytes("x\x1b[201~y\x03\x7f\xc2\x9b", true) == "\x1b[200~x[201~y\x1b[201~");
}

// A window that keeps what it was sent and answers when told to.
struct FakeTarget : PromptTarget {
    std::string agent;
    std::string busy;
    std::vector<std::string> received;
    Done done;

    std::string targetLabel() const override { return agent.empty() ? "Chat" : agent; }
    std::string agentName() const override { return agent; }
    std::string modelName() const override { return agent.empty() ? "m1" : ""; }
    std::string unready() const override { return busy; }
    bool sendPrompt(const std::string &text, Done d) override {
        received.push_back(text);
        done = std::move(d);
        return true;
    }
    void answer(long ms) {
        RunOutcome o;
        o.model = "m1";
        o.answer = "=1+1";
        o.totalMs = ms;
        done(o);
    }
};

void checkComparison(const std::string &tmp) {
    const ComparisonStore store("http://one", tmp + "/comparisons");
    FakeTarget first;
    FakeTarget second;
    FakeTarget agent;
    FakeTarget finished;
    agent.agent = "Claude Code";
    finished.agent = "omp";
    finished.busy = "finished";
    Broadcaster broadcaster([&](int id) -> PromptTarget * {
        for (FakeTarget *t : {&first, &second, &agent, &finished}) {
            if (t->targetId() == id) {
                return t;
            }
        }
        return nullptr;
    });
    const std::vector<int> ids{first.targetId(), second.targetId(), agent.targetId(), finished.targetId()};

    BroadcastReport report = broadcaster.send(store, "say \"hi\"\n```", ids, true);
    CHECK(report.error.empty());
    CHECK(report.sent == 2);
    CHECK(report.queued == 1);
    CHECK(report.skipped.size() == 1);
    CHECK(first.received.size() == 1);
    CHECK(agent.received.size() == 1);
    CHECK(second.received.empty());
    CHECK(finished.received.empty());
    CHECK(broadcaster.waiting(second.targetId()));
    CHECK(broadcaster.pump() == 0); // the first chat still answers
    first.answer(1000);
    CHECK(broadcaster.pump() == 1);
    CHECK(second.received.size() == 1);
    second.answer(3000);

    std::vector<Comparison> found = store.list();
    CHECK(found.size() == 1);
    if (found.size() != 1) {
        return;
    }
    const Comparison &c = found.front();
    CHECK(c.instance == "http://one");
    CHECK(c.runs.size() == 4);
    CHECK(c.runs[0].status == "done");
    CHECK(c.runs[1].label == "Chat (2)");
    CHECK(c.runs[1].totalMs == 3000);
    CHECK(c.runs[2].status == "sent");
    CHECK(c.runs[3].status == "skipped");
    CHECK(c.runs[3].skipReason == "finished");

    CHECK(store.update(c.id, 0, [](ComparisonRun &r) { r.verdict = kVerdictPass; }).empty());
    Comparison loaded;
    CHECK(store.load(c.id, loaded));
    CHECK(loaded.runs[0].verdict == kVerdictPass);
    CHECK(loaded.prompt == c.prompt);
    struct stat info {};
    const std::string file = tmp + "/comparisons/http%3A%2F%2Fone/" + c.id + ".json";
    CHECK(::stat(file.c_str(), &info) == 0 && (info.st_mode & 0777) == 0600);
    CHECK(!store.load("../" + c.id, loaded));
    CHECK(ComparisonStore("http://two", tmp + "/comparisons").list().empty());

    const std::vector<SummaryRow> rows = summarize(store.list());
    CHECK(rows.size() == 2); // the skipped window is not an attempt
    for (const auto &row : rows) {
        if (row.chat) {
            CHECK(row.subject == "m1" && row.attempts == 2 && row.pass == 1 && row.unrated == 1);
            CHECK(row.medianMs == 2000);
        } else {
            CHECK(row.subject == "Claude Code" && row.attempts == 1 && row.medianMs == -1);
        }
    }
    const std::string csv = exportCsv(store.list());
    CHECK(csv.find("\"'=1+1\"") != std::string::npos);
    CHECK(csv.find("\"say \"\"hi\"\"\n```\"") != std::string::npos);
    const std::string markdown = exportMarkdown(store.list());
    CHECK(markdown.find("````\nsay \"hi\"\n```\n````") != std::string::npos);

    // What still waits is recorded as cancelled.
    broadcaster.send(store, "again", {first.targetId(), second.targetId()}, true);
    broadcaster.cancel(second.targetId());
    first.answer(1);
    CHECK(broadcaster.pump() == 0);
    CHECK(second.received.size() == 1);

    CHECK(store.remove(c.id).empty());
    CHECK(!store.load(c.id, loaded));
}

} // namespace

static void checkResults() {
    CHECK(artifactName("../../.ssh/authorized_keys", "txt") == "authorized_keys.txt");
    CHECK(artifactName("-rf.svg", "svg") == "rf.svg");
    CHECK(artifactName("...", "csv") == "file.csv");
    const auto files = extractArtifacts("Tady je graf `graf.svg`:\n```svg\n<svg/>\n```\n"
                                        "```csv /etc/data.csv\na,b\n```\nProse\n```\n<svg></svg>\n```\n"
                                        "```\njust a note\n```\n```json\n{\"cut\":");
    CHECK(files.size() == 3);
    if (files.size() == 3) {
        CHECK(files[0].name == "graf.svg" && files[0].content == "<svg/>\n");
        CHECK(files[1].name == "data.csv");
        CHECK(files[2].name == "file-3.svg");
    }

    char pattern[] = "/tmp/mcprack-tui-results-XXXXXX";
    CHECK(::mkdtemp(pattern) != nullptr);
    const char *old = std::getenv("XDG_DATA_HOME");
    const std::string kept = old != nullptr ? old : "";
    ::setenv("XDG_DATA_HOME", pattern, 1);
    std::vector<std::string> paths;
    CHECK(saveArtifacts("http://x", "one", {{"a.csv", "1"}, {"a.csv", "2"}}, paths).empty());
    CHECK(paths.size() == 2 && paths[0] != paths[1]);
    struct stat st {};
    CHECK(!paths.empty() && ::stat(paths[0].c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
    CHECK(!saveArtifacts("http://x", "..", {}, paths).empty());

    const std::string run = std::string(pattern) + "/run";
    CHECK(writePrivateFile(run + "/results.jsonl",
                           "{\"model\":\"m\",\"task\":\"json\",\"rep\":1,\"verdict\":\"fail\","
                           "\"note\":\"=1+1\",\"total_ms\":2000,\"error\":\"\"}\n{\"mod")
              .empty());
    BenchRun before;
    CHECK(loadRun(run, before) && before.rows.size() == 1);
    CHECK(runCsv(before).find("\"'=1+1\"") != std::string::npos);
    BenchRun after = before;
    after.rows[0].verdict = "pass";
    before.tasks = {{"json", "a"}};
    after.tasks = {{"json", "b"}};
    const std::string compared = compareRuns(before, after);
    CHECK(compared.find("0/1 -> 1/1") != std::string::npos);
    CHECK(compared.find("changed") != std::string::npos);
    std::filesystem::remove_all(pattern);
    if (old != nullptr) {
        ::setenv("XDG_DATA_HOME", kept.c_str(), 1);
    } else {
        ::unsetenv("XDG_DATA_HOME");
    }
}

static void checkColumns() {
    // Room for everything: every column shows its whole content.
    CHECK((fitColumns({10, 5}, {40, 3}, 100) == std::vector<int>{40, 3}));
    // Narrow: short columns give up what they do not use.
    CHECK((fitColumns({10, 8}, {40, 3}, 20) == std::vector<int>{17, 3}));
    // Cut columns share the space evenly.
    CHECK((fitColumns({5, 5}, {50, 50}, 21) == std::vector<int>{11, 10}));
    // Too narrow: preferred widths stay, the list scrolls.
    CHECK((fitColumns({10, 10}, {20, 20}, 8) == std::vector<int>{10, 10}));
    // The skills list in a wide window: the name in full, the description gets the rest.
    CHECK((fitColumns({9, 24, 60}, {8, 33, 400}, 230) == std::vector<int>{8, 33, 189}));
}

// Cells of a UTF-8 row: every character the caterpillar uses is one wide.
int cellsOf(const std::string &row) {
    return static_cast<int>(std::count_if(row.begin(), row.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}

void checkCaterpillar() {
    using std::chrono::milliseconds;
    Caterpillar::Time now{};
    const auto after = [&now](Caterpillar &c, int ms, int width) {
        std::string row;
        for (; ms > 0; ms -= 50) {
            now += milliseconds(50);
            row = c.frame(now, width);
        }
        return row;
    };

    Caterpillar c(1);
    CHECK(!c.active() && c.frame(now, 20).empty());
    c.complete(now);
    CHECK(!c.active());

    // One stride forward.
    c.start(now);
    CHECK(c.active() && c.frame(now, 20) == "▂▂▂▂●");
    CHECK(after(c, 250, 20) == " ▂Ω▂●");
    CHECK(after(c, 250, 20) == "  ▂Ω●");
    CHECK(after(c, 250, 20) == "  ▂Ω▂●");
    CHECK(after(c, 250, 20) == "  ▂▂▂▂●");
    CHECK(after(c, 50, 20) == "  ▂▂▂▂●");

    // Both ends of a narrow row: it turns round and comes back.
    Caterpillar narrow(1);
    narrow.start(now);
    CHECK(after(narrow, 1050, 8) == "  ●▂▂▂▂");
    CHECK(after(narrow, 250, 8) == "  ●▂Ω▂");
    CHECK(after(narrow, 250, 8) == "  ●Ω▂");
    CHECK(after(narrow, 250, 8) == " ●▂Ω▂");
    CHECK(after(narrow, 300, 8) == "▂▂▂▂●");

    // Never wider than asked, whatever the width does, rests included.
    Caterpillar wandering(7);
    wandering.start(now);
    bool rested = false;
    for (int i = 0; i < 2000; ++i) {
        const int width = i % 400 < 200 ? 30 : Caterpillar::kMinWidth + i % 5;
        const std::string row = after(wandering, 50, width);
        CHECK(!row.empty() && cellsOf(row) <= width);
        rested = rested || row.find('?') != std::string::npos || row.find('z') != std::string::npos;
    }
    CHECK(rested);

    // Too narrow: nothing is drawn, but it stays alive.
    CHECK(after(wandering, 500, Caterpillar::kMinWidth - 1).empty() && wandering.active());
    CHECK(after(wandering, 500, 0).empty() && wandering.active());

    // It rests after five seconds and crawls on.
    Caterpillar resting(3);
    resting.start(now);
    const std::string stopped = after(resting, 5300, 40);
    CHECK(after(resting, 2000, 40) == stopped);
    CHECK(after(resting, 4000, 40) != stopped);

    // A long stall moves it only a little.
    Caterpillar stalled(1);
    stalled.start(now);
    now += std::chrono::seconds(60);
    CHECK(stalled.frame(now, 20) == "▂▂▂▂●");

    c.complete(now);
    CHECK(after(c, 50, 20) == "   ▂Ω●");
    CHECK(after(c, 250, 20) == "  ▂▂▂▂●");
    CHECK(after(c, 1000, 20).empty() && !c.active());

    c.start(now);
    c.stop();
    CHECK(!c.active() && c.frame(now, 20).empty());

    Caterpillar plain(1, true);
    plain.start(now);
    CHECK(plain.frame(now, 20) == "____o");
}

std::string flat(const std::vector<StyledLine> &lines) {
    std::string out;
    for (const auto &line : lines) {
        for (const auto &span : line) {
            out += span.text;
        }
        out += '\n';
    }
    return out;
}

// One cell for every code point, two from U+3000 on.
int testCells(const std::string &text) {
    int width = 0;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if ((c & 0xC0) != 0x80) {
            width += c >= 0xE3 ? 2 : 1;
        }
    }
    return width;
}

std::string md(const std::string &text, int width = 40) { return flat(renderMarkdown(text, width, testCells)); }

bool styled(const std::string &markdown, const std::string &text, unsigned style) {
    for (const auto &line : renderMarkdown(markdown, 40, testCells)) {
        for (const auto &span : line) {
            if (span.text.find(text) != std::string::npos && (span.style & style) == style) {
                return true;
            }
        }
    }
    return false;
}

void checkMarkdown() {
    CHECK(md("# Title\ntext") == "Title\n\ntext\n");
    CHECK(styled("# Title", "Title", kHeading | kBold));
    CHECK(md("**b** *i* ~~s~~ `c`") == "b i s c\n");
    CHECK(styled("**b**", "b", kBold) && styled("*i*", "i", kItalic) && styled("~~s~~", "s", kStrike));
    CHECK(styled("`c`", "c", kCode));
    CHECK(md("one\ntwo") == "one\ntwo\n");
    CHECK(md("- a\n- b\n  - c") == "• a\n• b\n  • c\n");
    CHECK(md("3. a\n4. b") == "3. a\n4. b\n");
    CHECK(md("- a\n\n- b") == "• a\n\n• b\n");
    CHECK(md("- [x] done\n- [ ] open") == "• [x] done\n• [ ] open\n");
    CHECK(md("- aaaa bbbb", 8) == "• aaaa\n  bbbb\n");
    CHECK(md("> q\n> r") == "│ q\n│ r\n");
    CHECK(md("```sh\n  ls -l\n```", 10) == "sh        \n  ls -l   \n");
    CHECK(md("```\nabcdef\n```", 4) == "abcd\nef  \n"); // cut, nothing lost
    CHECK(md("```\nopen", 6) == "open  \n");
    CHECK(md("| a | n |\n|---|--:|\n| x | 1 |\n| yy | 22 |") == "a  │  n\n───┼───\nx  │  1\nyy │ 22\n");
    CHECK(md("| name | value |\n|---|---|\n| first | second |", 10) == "name:\nfirst\nvalue:\nsecond\n");
    CHECK(md("[text](http://e.x/a)") == "text (http://e.x/a)\n");
    CHECK(md("<http://e.x/a>") == "http://e.x/a\n");
    CHECK(styled("[text](http://e.x)", "text", kLink));
    CHECK(md("---", 3) == "───\n");
    CHECK(md("a &amp; &#x41; &unknown;") == "a & A &unknown;\n");
    CHECK(md("<b>x</b>") == "<b>x</b>\n");
    CHECK(md("&#27;[31m").find('\x1b') == std::string::npos);
    CHECK(md("a\x1b[2Jb\tc") == "a [2Jb    c\n");
    CHECK(md("`a\x07`").find('\x07') == std::string::npos);
    CHECK(md("") == "\n");
    CHECK(md("[a]: http://e.x") == "[a]: http://e.x\n"); // nothing to format
    CHECK(md(std::string(5000, '>') + " deep").find("deep") != std::string::npos);
    std::string nested;
    for (int i = 0; i < 100; ++i) {
        nested += std::string(static_cast<std::size_t>(i * 2), ' ') + "- x\n";
    }
    CHECK(!md(nested).empty());

    const std::string sample = "# Nadpis žluťoučký\n\n**tučné** a *kurzíva* 漢字漢字 [odkaz](http://e.x/dlouha/cesta)\n\n"
                               "- položka\n  1. vnořená\n     > citace\n\n```cpp\nint main() {}\n```\n\n"
                               "| sloupec | druhý sloupec |\n|:-:|---|\n| á | 漢字 |\n\n***\n";
    for (int width = 2; width <= 80; ++width) {
        for (const auto &line : renderMarkdown(sample, width, testCells)) {
            int used = 0;
            for (const auto &span : line) {
                used += testCells(span.text);
            }
            CHECK(used <= width);
        }
    }
    // As the answer arrives.
    for (std::size_t n = 0; n <= sample.size(); ++n) {
        renderMarkdown(sample.substr(0, n), 30, testCells);
    }
}

int main(int argc, char **argv) {
    checkColumns();
    checkResults();
    if (argc > 1) {
        checkApi(argv[1]);
        checkStreaming(argv[1]);
    } else {
        checkSettings();
        checkUtil();
        checkModelSelection();
        checkFields();
        checkCaterpillar();
        checkChatStream();
        checkMarkdown();
        checkPaste();
        char templ[] = "/tmp/mcprack-tui-check-XXXXXX";
        const char *tmp = ::mkdtemp(templ);
        CHECK(tmp != nullptr);
        if (tmp != nullptr) {
            checkChatStore(tmp);
            checkToolHistory(tmp);
            checkComparison(tmp);
            checkSync(tmp);
            checkAgents(tmp);
            checkAgentPreparation();
            std::filesystem::remove_all(tmp);
        }
    }
    std::cout << (failures == 0 ? "OK" : "FAILED") << '\n';
    return failures == 0 ? 0 : 1;
}

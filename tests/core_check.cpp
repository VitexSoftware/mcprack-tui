// Usage: core-check            offline checks
//        core-check BASE_URL   checks against tests/run_api_check.py
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Chat.h"
#include "mcpracktui/Fields.h"
#include "mcpracktui/AgentTools.h"
#include "mcpracktui/SyncTools.h"
#include "mcpracktui/Util.h"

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
    c.messages = {{"user", "q"}, {"assistant", "half", true}};
    CHECK(store.save(c).empty());
    CHECK(!c.id.empty() && c.created > 0);

    Conversation back;
    CHECK(store.load(c.id, back));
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

} // namespace

int main(int argc, char **argv) {
    if (argc > 1) {
        checkApi(argv[1]);
        checkStreaming(argv[1]);
    } else {
        checkSettings();
        checkUtil();
        checkFields();
        checkChatStream();
        char templ[] = "/tmp/mcprack-tui-check-XXXXXX";
        const char *tmp = ::mkdtemp(templ);
        CHECK(tmp != nullptr);
        if (tmp != nullptr) {
            checkChatStore(tmp);
            checkSync(tmp);
            checkAgents(tmp);
            std::filesystem::remove_all(tmp);
        }
    }
    std::cout << (failures == 0 ? "OK" : "FAILED") << '\n';
    return failures == 0 ? 0 : 1;
}

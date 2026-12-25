#pragma once

#include "mcpracktui/Settings.h"

#include <deque>
#include <functional>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

namespace mcpracktui {

struct ApiRequest {
    std::string method = "GET";
    std::string path;        // below /api/v1, already percent-encoded
    nlohmann::json body;     // null = no body
    bool root = false;       // path below the base URL, sent without the token (/health)
    bool llm = false;        // path below /llm/v1 (the LLM gateway), sent with the token
    // Set for a stream: receives the body of a successful answer in pieces.
    // It runs inside libcurl, so it must only store the data.
    std::function<void(const std::string &)> onData = {};
    long timeoutMs = 0; // of the whole request without onData, 0 = the client's
};

struct ApiResponse {
    bool ok = false;
    int status = 0;            // HTTP status, 0 = no answer
    nlohmann::json data;       // the "data" member of the envelope
    nlohmann::json pagination; // {page, per_page, total, pages} or null
    std::string code;          // machine-readable error code
    std::string error;         // text for the user
};

// REST client for one mcprack instance. Redirects are never followed and the
// token goes only over https or loopback (see validateSettings()).
class ApiClient {
public:
    ApiClient();
    ~ApiClient();
    ApiClient(const ApiClient &) = delete;
    ApiClient &operator=(const ApiClient &) = delete;

    void configure(const Settings &settings) { settings_ = settings; }
    const Settings &settings() const { return settings_; }
    void setTimeouts(long connectMs, long totalMs);
    // Called with "METHOD /path" for every request - never with the token.
    void setRequestObserver(std::function<void(const std::string &)> observer) { observer_ = std::move(observer); }

    // Blocking; for modal actions.
    ApiResponse request(const ApiRequest &request) const;
    ApiResponse get(const std::string &path) const { return request({"GET", path, nullptr, false}); }
    // Every page of a list. Fails as a whole when any page fails.
    ApiResponse fetchAll(const std::string &path) const;

private:
    friend class AsyncApiQueue;

    Settings settings_;
    long connectMs_ = 10000;
    long totalMs_ = 30000;
    std::function<void(const std::string &)> observer_;
};

// One request at a time without blocking the UI; pump() from idle().
class AsyncApiQueue {
public:
    using Callback = std::function<void(const ApiResponse &)>;

    AsyncApiQueue();
    ~AsyncApiQueue();
    AsyncApiQueue(const AsyncApiQueue &) = delete;
    AsyncApiQueue &operator=(const AsyncApiQueue &) = delete;

    void enqueue(const ApiClient &client, ApiRequest request, Callback callback);
    // `wait`: block a few milliseconds for the socket.
    void pump(bool wait = true);
    // Drops the running and the waiting requests; no callback is called.
    void cancel();
    bool busy() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcpracktui

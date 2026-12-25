#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <curl/curl.h>

namespace mcpracktui {

namespace {

constexpr std::size_t kMaxResponseBytes = 16u * 1024u * 1024u;
constexpr int kMaxPages = 200;
// A stream has no total timeout; it ends when nothing arrives for this long.
// A local model may need minutes to load.
constexpr long kStreamIdleSeconds = 600;

// One libcurl easy handle with everything it points to.
class Transfer {
public:
    Transfer(const Settings &settings, const ApiRequest &request, long connectMs, long totalMs) : request_(request) {
        response_.error = validateSettings(settings);
        if (!response_.error.empty()) {
            response_.code = "not_configured";
            return;
        }
        easy_ = curl_easy_init();
        if (easy_ == nullptr) {
            response_.error = "curl_easy_init failed";
            return;
        }
        const std::string url = settings.url + (request.root ? "" : request.llm ? "/llm/v1" : "/api/v1") + request.path;
        curl_easy_setopt(easy_, CURLOPT_URL, url.c_str());
        curl_easy_setopt(easy_, CURLOPT_PATH_AS_IS, 1L);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(easy_, CURLOPT_PROTOCOLS_STR, "http,https");
#else // Ubuntu 22.04
        curl_easy_setopt(easy_, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
        curl_easy_setopt(easy_, CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(easy_, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(easy_, CURLOPT_CONNECTTIMEOUT_MS, connectMs);
        if (request.onData) {
            curl_easy_setopt(easy_, CURLOPT_LOW_SPEED_LIMIT, 1L);
            curl_easy_setopt(easy_, CURLOPT_LOW_SPEED_TIME, kStreamIdleSeconds);
        } else {
            curl_easy_setopt(easy_, CURLOPT_TIMEOUT_MS, request.timeoutMs > 0 ? request.timeoutMs : totalMs);
        }
        curl_easy_setopt(easy_, CURLOPT_USERAGENT, "mcprack-tui/" MCPRACK_TUI_VERSION);
        curl_easy_setopt(easy_, CURLOPT_ERRORBUFFER, errorBuffer_);
        curl_easy_setopt(easy_, CURLOPT_WRITEFUNCTION, &Transfer::onBody);
        curl_easy_setopt(easy_, CURLOPT_WRITEDATA, this);
        curl_easy_setopt(easy_, CURLOPT_PRIVATE, this);

        headers_ = curl_slist_append(headers_, request.onData ? "Accept: text/event-stream" : "Accept: application/json");
        if (!request.root) {
            headers_ = curl_slist_append(headers_, ("Authorization: Bearer " + settings.token).c_str());
        }
        if (request.llm) {
            headers_ = curl_slist_append(headers_, "X-MCPRack-Client: mcprack-tui"); // shown in the usage
        }
        if (request.method != "GET") {
            curl_easy_setopt(easy_, CURLOPT_CUSTOMREQUEST, request_.method.c_str());
            if (request.method != "DELETE" || !request.body.is_null()) {
                body_ = request.body.is_null()
                            ? "{}"
                            : request.body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
                headers_ = curl_slist_append(headers_, "Content-Type: application/json");
                headers_ = curl_slist_append(headers_, "Expect:");
                curl_easy_setopt(easy_, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body_.size()));
                curl_easy_setopt(easy_, CURLOPT_POSTFIELDS, body_.c_str());
            }
        }
        curl_easy_setopt(easy_, CURLOPT_HTTPHEADER, headers_);
    }

    ~Transfer() {
        curl_easy_cleanup(easy_);
        curl_slist_free_all(headers_);
    }
    Transfer(const Transfer &) = delete;
    Transfer &operator=(const Transfer &) = delete;

    CURL *handle() const { return easy_; }

    ApiResponse finish(CURLcode result) {
        if (easy_ == nullptr) {
            return response_;
        }
        long status = 0;
        curl_easy_getinfo(easy_, CURLINFO_RESPONSE_CODE, &status);
        response_.status = static_cast<int>(status);

        if (result != CURLE_OK) {
            response_.code = result == CURLE_OPERATION_TIMEDOUT ? "timeout" : "network";
            response_.error = tooLarge_ ? std::string(_("The answer is too large."))
                                        : std::string(errorBuffer_[0] != '\0' ? errorBuffer_
                                                                              : curl_easy_strerror(result));
            // Nothing of a request which never left can have been carried out,
            // e.g. when connecting or the TLS handshake timed out.
            long sent = 0;
            curl_easy_getinfo(easy_, CURLINFO_REQUEST_SIZE, &sent);
            if (request_.method != "GET" && !request_.onData && sent > 0) {
                response_.error += std::string("\n") +
                                   _("The change may have been carried out anyway - refresh before trying again.");
            }
            return response_;
        }

        if (request_.onData && status >= 200 && status < 300) {
            response_.ok = true; // the body went to onData
            return response_;
        }

        const auto json = nlohmann::json::parse(raw_, nullptr, false);
        if (status >= 200 && status < 300) {
            if (raw_.empty()) {
                response_.ok = true; // 204
            } else if (json.is_discarded()) {
                response_.code = "invalid_json";
                response_.error = _("The server did not answer with JSON. Is the URL really a mcprack instance?");
            } else {
                response_.ok = true;
                response_.data = json.is_object() && json.contains("data") ? json["data"] : json;
                response_.pagination = jsonAt(json, "pagination");
            }
            return response_;
        }

        if (status >= 300 && status < 400) {
            response_.code = "redirect";
            response_.error = _("The server answered with a redirect, which is not followed because the API token "
                                "must not leave the configured host. Correct MCPRACK_URL.");
            return response_;
        }
        const auto error = jsonAt(json, "error");
        response_.code = jsonToString(jsonAt(error, "code"));
        response_.error = sanitize(jsonToString(jsonAt(error, "message"))).substr(0, 600);
        if (request_.root && json.is_object()) {
            response_.data = json; // /health answers 503 with details
        }
        if (response_.error.empty()) {
            response_.error = _("The server refused the request.");
        }
        response_.error = "HTTP " + std::to_string(status) + ": " + response_.error;
        if (status == 401) {
            response_.error += std::string("\n") + _("The API token is invalid, expired or revoked.");
        } else if (status == 429) {
            curl_off_t wait = 0;
            curl_easy_getinfo(easy_, CURLINFO_RETRY_AFTER, &wait);
            if (wait > 0) {
                response_.error += std::string("\n") + _("Try again in (seconds):") + " " + std::to_string(wait);
            }
        }
        return response_;
    }

private:
    static std::size_t onBody(char *data, std::size_t size, std::size_t count, void *self) {
        auto *t = static_cast<Transfer *>(self);
        const std::size_t bytes = size * count;
        t->received_ += bytes;
        if (t->received_ > kMaxResponseBytes) {
            t->tooLarge_ = true;
            return 0;
        }
        long status = 0;
        curl_easy_getinfo(t->easy_, CURLINFO_RESPONSE_CODE, &status);
        if (t->request_.onData && status >= 200 && status < 300) {
            t->request_.onData(std::string(data, bytes));
        } else {
            t->raw_.append(data, bytes);
        }
        return bytes;
    }

    ApiRequest request_;
    CURL *easy_ = nullptr;
    curl_slist *headers_ = nullptr;
    std::string body_;
    std::string raw_;
    std::size_t received_ = 0;
    char errorBuffer_[CURL_ERROR_SIZE] = {};
    bool tooLarge_ = false;
    ApiResponse response_;
};

} // namespace

ApiClient::ApiClient() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

ApiClient::~ApiClient() {
    curl_global_cleanup();
}

void ApiClient::setTimeouts(long connectMs, long totalMs) {
    connectMs_ = connectMs;
    totalMs_ = totalMs;
}

ApiResponse ApiClient::request(const ApiRequest &request) const {
    if (observer_) {
        observer_(request.method + " " + request.path);
    }
    Transfer transfer(settings_, request, connectMs_, totalMs_);
    return transfer.finish(transfer.handle() != nullptr ? curl_easy_perform(transfer.handle()) : CURLE_OK);
}

ApiResponse ApiClient::fetchAll(const std::string &path) const {
    const std::string base = path + (path.find('?') == std::string::npos ? "?" : "&") + "per_page=200&page=";
    ApiResponse all;
    nlohmann::json rows = nlohmann::json::array();
    for (int page = 1; page <= kMaxPages; ++page) {
        ApiResponse r = get(base + std::to_string(page));
        if (!r.ok) {
            return r;
        }
        if (!r.data.is_array()) {
            r.ok = false;
            r.error = _("The server returned an unexpected answer.");
            return r;
        }
        for (auto &item : r.data) {
            rows.push_back(std::move(item));
        }
        if (page >= jsonToInt(r.pagination, "pages", 1)) {
            all = std::move(r);
            all.data = std::move(rows);
            return all;
        }
    }
    all.error = _("The answer is too large.");
    return all;
}

struct AsyncApiQueue::Impl {
    struct Job {
        const ApiClient *client;
        ApiRequest request;
        Callback callback;
    };
    CURLM *multi = curl_multi_init();
    std::deque<Job> pending;
    std::unique_ptr<Transfer> current;
    Callback callback;
};

AsyncApiQueue::AsyncApiQueue() : impl_(std::make_unique<Impl>()) {
}

AsyncApiQueue::~AsyncApiQueue() {
    cancel();
    curl_multi_cleanup(impl_->multi);
}

void AsyncApiQueue::cancel() {
    impl_->pending.clear();
    if (impl_->current && impl_->current->handle() != nullptr) {
        curl_multi_remove_handle(impl_->multi, impl_->current->handle());
    }
    impl_->current.reset();
    impl_->callback = nullptr;
}

void AsyncApiQueue::enqueue(const ApiClient &client, ApiRequest request, Callback callback) {
    impl_->pending.push_back({&client, std::move(request), std::move(callback)});
}

bool AsyncApiQueue::busy() const {
    return impl_->current != nullptr || !impl_->pending.empty();
}

void AsyncApiQueue::pump(bool wait) {
    bool done = false;
    CURLcode result = CURLE_OK;
    if (!impl_->current) {
        if (impl_->pending.empty()) {
            return;
        }
        Impl::Job job = std::move(impl_->pending.front());
        impl_->pending.pop_front();
        if (job.client->observer_) {
            job.client->observer_(job.request.method + " " + job.request.path);
        }
        impl_->current = std::make_unique<Transfer>(job.client->settings_, job.request, job.client->connectMs_,
                                                    job.client->totalMs_);
        impl_->callback = std::move(job.callback);
        if (impl_->current->handle() == nullptr) {
            done = true;
        } else {
            curl_multi_add_handle(impl_->multi, impl_->current->handle());
        }
    }
    if (!done) {
        int running = 0;
        curl_multi_perform(impl_->multi, &running);
        // idle() comes only every few tens of milliseconds; a short wait for
        // the socket spares several of these rounds on a fast network.
        for (int i = 0; wait && running > 0 && i < 4; ++i) {
            int ready = 0;
            curl_multi_poll(impl_->multi, nullptr, 0, 5, &ready);
            curl_multi_perform(impl_->multi, &running);
        }
        int left = 0;
        while (CURLMsg *msg = curl_multi_info_read(impl_->multi, &left)) {
            if (msg->msg == CURLMSG_DONE) {
                done = true;
                result = msg->data.result;
            }
        }
        if (!done) {
            return;
        }
        curl_multi_remove_handle(impl_->multi, impl_->current->handle());
    }
    // The callback may enqueue or pump again, so leave a clean state first.
    const ApiResponse response = impl_->current->finish(result);
    const Callback callback = std::move(impl_->callback);
    impl_->callback = nullptr;
    impl_->current.reset();
    if (callback) {
        callback(response);
    }
}

} // namespace mcpracktui

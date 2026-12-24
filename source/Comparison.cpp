#include "mcpracktui/Comparison.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <tuple>

#include <unistd.h>

namespace mcpracktui {

namespace fs = std::filesystem;

PromptTarget::PromptTarget() {
    static int count = 0;
    id_ = ++count;
    serial_ = std::to_string(std::time(nullptr)) + "-" + std::to_string(::getpid()) + "-" + std::to_string(id_);
}

std::string csvCell(std::string text) {
    if (!text.empty() && std::string("=+-@\t\r").find(text[0]) != std::string::npos) {
        text.insert(text.begin(), '\'');
    }
    std::string out = "\"";
    for (char c : text) {
        out += c;
        if (c == '"') {
            out += '"';
        }
    }
    return out + "\"";
}

namespace {

struct TextField {
    const char *key;
    std::string ComparisonRun::*value;
};

constexpr TextField kTextFields[] = {
    {"label", &ComparisonRun::label},       {"agent", &ComparisonRun::agent},
    {"model", &ComparisonRun::model},       {"settings", &ComparisonRun::settings},
    {"status", &ComparisonRun::status},     {"serial", &ComparisonRun::serial},
    {"answer", &ComparisonRun::answer},     {"screen", &ComparisonRun::screen},
    {"finish_reason", &ComparisonRun::finishReason},
    {"error", &ComparisonRun::error},       {"skip_reason", &ComparisonRun::skipReason},
    {"verdict", &ComparisonRun::verdict},   {"note", &ComparisonRun::note},
};

long number(const nlohmann::json &data, const char *key) {
    const auto v = jsonAt(data, key);
    return v.is_number_integer() ? v.get<long>() : -1;
}

std::string seconds(long ms) {
    if (ms < 0) {
        return "";
    }
    return std::to_string(ms / 1000) + "." + std::to_string(ms / 100 % 10);
}

std::string count(int n) { return n < 0 ? "" : std::to_string(n); }

// A table cell stays on one line and cannot end the column.
std::string cell(const std::string &text) {
    std::string out;
    for (char c : sanitize(text)) {
        if (c == '|') {
            out += '\\';
        }
        out += c;
    }
    return out;
}

// Longer than any run of backticks inside, so the answer cannot leave it.
std::string fenced(const std::string &text) {
    std::size_t longest = 2;
    std::size_t run = 0;
    for (char c : text) {
        run = c == '`' ? run + 1 : 0;
        longest = std::max(longest, run);
    }
    const std::string fence(longest + 1, '`');
    return fence + "\n" + text + "\n" + fence + "\n";
}


} // namespace

nlohmann::json toJson(const Comparison &comparison) {
    nlohmann::json runs = nlohmann::json::array();
    for (const auto &r : comparison.runs) {
        nlohmann::json item;
        for (const auto &f : kTextFields) {
            item[f.key] = r.*f.value;
        }
        item["first_message"] = r.firstMessage;
        item["first_text_ms"] = r.firstTextMs;
        item["total_ms"] = r.totalMs;
        item["prompt_tokens"] = r.promptTokens;
        item["completion_tokens"] = r.completionTokens;
        runs.push_back(std::move(item));
    }
    return {{"instance", comparison.instance},
            {"prompt", comparison.prompt},
            {"created", comparison.created},
            {"runs", std::move(runs)}};
}

bool fromJson(const nlohmann::json &data, Comparison &comparison) {
    const auto runs = jsonAt(data, "runs");
    const auto prompt = jsonAt(data, "prompt");
    if (!runs.is_array() || !prompt.is_string()) {
        return false;
    }
    Comparison c;
    c.instance = jsonToString(jsonAt(data, "instance"));
    c.prompt = prompt.get<std::string>();
    c.created = std::max(0L, number(data, "created"));
    for (const auto &item : runs) {
        if (!item.is_object()) {
            return false;
        }
        ComparisonRun r;
        for (const auto &f : kTextFields) {
            const auto v = jsonAt(item, f.key);
            if (v.is_string()) {
                r.*f.value = v.get<std::string>();
            }
        }
        r.firstMessage = jsonToBool(item, "first_message");
        r.firstTextMs = number(item, "first_text_ms");
        r.totalMs = number(item, "total_ms");
        r.promptTokens = static_cast<int>(number(item, "prompt_tokens"));
        r.completionTokens = static_cast<int>(number(item, "completion_tokens"));
        c.runs.push_back(std::move(r));
    }
    comparison = std::move(c);
    return true;
}

std::string verdictName(const std::string &verdict) {
    if (verdict == kVerdictPass) {
        return _("solved");
    }
    if (verdict == kVerdictPartial) {
        return _("partly");
    }
    if (verdict == kVerdictFail) {
        return _("failed to solve");
    }
    return _("not rated");
}

std::string statusName(const std::string &status) {
    if (status == "queued") {
        return _("waiting");
    }
    if (status == "running") {
        return _("answering");
    }
    if (status == "sent") {
        return _("sent");
    }
    if (status == "done") {
        return _("answered");
    }
    return _("skipped");
}

std::string localTime(std::int64_t time) {
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm local{};
    char text[32] = "";
    if (localtime_r(&t, &local) != nullptr) {
        std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local);
    }
    return text;
}

std::vector<SummaryRow> summarize(const std::vector<Comparison> &comparisons) {
    std::map<std::tuple<bool, std::string, std::string>, std::pair<SummaryRow, std::vector<long>>> groups;
    for (const auto &c : comparisons) {
        for (const auto &r : c.runs) {
            if (r.status != "sent" && r.status != "done") {
                continue;
            }
            const bool chat = r.agent.empty();
            std::string subject = chat ? r.model : r.agent + (r.model.empty() ? "" : " / " + r.model);
            auto &group = groups[{chat, subject, r.settings}];
            SummaryRow &row = group.first;
            row.chat = chat;
            row.subject = std::move(subject);
            row.settings = r.settings;
            ++row.attempts;
            ++(r.verdict == kVerdictPass      ? row.pass
               : r.verdict == kVerdictPartial ? row.partial
               : r.verdict == kVerdictFail    ? row.fail
                                              : row.unrated);
            if (chat && r.error.empty() && r.totalMs >= 0) {
                group.second.push_back(r.totalMs);
            }
        }
    }
    std::vector<SummaryRow> rows;
    for (auto &group : groups) {
        SummaryRow row = group.second.first;
        auto &times = group.second.second;
        if (!times.empty()) {
            std::sort(times.begin(), times.end());
            const std::size_t middle = times.size() / 2;
            row.medianMs = times.size() % 2 ? times[middle] : (times[middle - 1] + times[middle]) / 2;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

std::string exportMarkdown(const std::vector<Comparison> &comparisons) {
    const auto line = [](const char *name, const std::string &value) {
        return value.empty() ? std::string() : std::string("- ") + name + ": " + sanitize(value) + "\n";
    };
    std::string out = std::string("# ") + _("Verified capabilities") + "\n\n";
    out += std::string("| ") + _("Kind") + " | " + _("Model or agent") + " | " + _("Settings") + " | " +
           _("Attempts") + " | " + _("Solved") + " | " + _("Partly") + " | " + _("Failed") + " | " + _("Not rated") +
           " | " + _("Median time (s)") + " |\n|---|---|---|---|---|---|---|---|---|\n";
    for (const auto &row : summarize(comparisons)) {
        out += std::string("| ") + (row.chat ? _("model alone") : _("agent")) + " | " + cell(row.subject) + " | " +
               cell(row.settings) + " | " + std::to_string(row.attempts) + " | " + std::to_string(row.pass) + " | " +
               std::to_string(row.partial) + " | " + std::to_string(row.fail) + " | " +
               std::to_string(row.unrated) + " | " + seconds(row.medianMs) + " |\n";
    }
    for (const auto &c : comparisons) {
        out += "\n## " + localTime(c.created) + " " + sanitize(c.instance) + "\n\n" + fenced(c.prompt);
        for (const auto &r : c.runs) {
            out += "\n### " + sanitize(r.label) + " - " + verdictName(r.verdict) + "\n\n";
            out += line(_("Status"), statusName(r.status));
            out += line(_("Model"), r.model);
            out += line(_("Settings"), r.settings);
            out += line(_("Reason"), r.skipReason);
            out += line(_("First text after (s)"), seconds(r.firstTextMs));
            out += line(_("Total time (s)"), seconds(r.totalMs));
            out += line(_("Tokens"), r.promptTokens < 0 ? ""
                                                        : std::to_string(r.promptTokens) + " + " +
                                                              count(r.completionTokens));
            if (r.agent.empty() && r.status == "done") {
                out += line(_("Conversation"), r.firstMessage ? _("first message") : _("continued"));
            }
            out += line(_("Error"), r.error);
            out += line(_("Note"), r.note);
            const std::string &text = r.answer.empty() ? r.screen : r.answer;
            if (!text.empty()) {
                out += "\n" + fenced(text);
            }
        }
    }
    return out;
}

std::string exportCsv(const std::vector<Comparison> &comparisons) {
    std::string out = "time,instance,prompt,kind,label,agent,model,settings,status,verdict,note,first_message,"
                      "first_text_s,total_s,prompt_tokens,completion_tokens,finish_reason,error,answer\r\n";
    for (const auto &c : comparisons) {
        for (const auto &r : c.runs) {
            const std::string cells[] = {localTime(c.created),
                                         c.instance,
                                         c.prompt,
                                         r.agent.empty() ? "chat" : "agent",
                                         r.label,
                                         r.agent,
                                         r.model,
                                         r.settings,
                                         r.status,
                                         r.verdict,
                                         r.note,
                                         r.agent.empty() ? (r.firstMessage ? "yes" : "no") : "",
                                         seconds(r.firstTextMs),
                                         seconds(r.totalMs),
                                         count(r.promptTokens),
                                         count(r.completionTokens),
                                         r.finishReason,
                                         r.error.empty() ? r.skipReason : r.error,
                                         r.answer.empty() ? r.screen : r.answer};
            std::string row;
            for (const auto &value : cells) {
                row += (row.empty() ? "" : ",") + csvCell(value);
            }
            out += row + "\r\n";
        }
    }
    return out;
}

std::string defaultComparisonDirectory() {
    const char *xdg = std::getenv("XDG_DATA_HOME");
    const std::string base = (xdg != nullptr && xdg[0] == '/') ? xdg : expandHome("~/.local/share");
    return base + "/mcprack-tui/comparisons";
}

ComparisonStore::ComparisonStore(const std::string &instanceUrl, const std::string &base)
    : instance_(instanceUrl), base_(base), directory_(base + "/" + urlEncode(instanceUrl)) {
}

std::string ComparisonStore::path(const std::string &id) const {
    // Ids are file names we made; never let one leave the directory.
    const bool valid = !id.empty() && id.find_first_not_of("0123456789abcdef-") == std::string::npos;
    return valid ? directory_ + "/" + id + ".json" : std::string();
}

std::string ComparisonStore::save(Comparison &comparison) const {
    const std::string error = makePrivateDirectories(base_, directory_);
    if (!error.empty()) {
        return error;
    }
    if (comparison.created == 0) {
        comparison.created = static_cast<std::int64_t>(std::time(nullptr));
    }
    comparison.instance = instance_;
    if (comparison.id.empty()) {
        comparison.id = newFileId(comparison.created);
    }
    const std::string file = path(comparison.id);
    if (file.empty()) {
        return _("Invalid conversation name.");
    }
    return writePrivateFile(file, toJson(comparison).dump(1, ' ', false, nlohmann::json::error_handler_t::replace));
}

bool ComparisonStore::load(const std::string &id, Comparison &comparison) const {
    const std::string file = path(id);
    std::error_code ec;
    if (file.empty() || !fs::is_regular_file(file, ec) || fs::file_size(file, ec) > 32u * 1024u * 1024u) {
        return false;
    }
    std::ifstream in(file);
    if (!in || !fromJson(nlohmann::json::parse(in, nullptr, false), comparison)) {
        return false;
    }
    comparison.id = id;
    return true;
}

std::vector<Comparison> ComparisonStore::list() const {
    std::vector<Comparison> found;
    std::error_code ec;
    for (fs::directory_iterator it(directory_, ec), end; !ec && it != end; it.increment(ec)) {
        Comparison c;
        if (it->path().extension() == ".json" && load(it->path().stem().string(), c)) {
            found.push_back(std::move(c));
        }
    }
    std::sort(found.begin(), found.end(), [](const Comparison &a, const Comparison &b) {
        return a.created != b.created ? a.created > b.created : a.id > b.id;
    });
    return found;
}

std::string ComparisonStore::remove(const std::string &id) const {
    std::error_code ec;
    fs::remove(path(id), ec);
    return ec ? ec.message() : std::string();
}

std::string ComparisonStore::update(const std::string &id, std::size_t run,
                                    const std::function<void(ComparisonRun &)> &change) const {
    Comparison c;
    if (!load(id, c) || run >= c.runs.size()) {
        return {};
    }
    change(c.runs[run]);
    return save(c);
}

void numberDuplicates(std::vector<std::string *> labels) {
    std::map<std::string, int> seen;
    for (std::string *label : labels) {
        const int n = ++seen[*label];
        if (n > 1) {
            *label += " (" + std::to_string(n) + ")";
        }
    }
}

BroadcastReport Broadcaster::send(const ComparisonStore &store, const std::string &prompt,
                                  const std::vector<int> &ids, bool sequential) {
    BroadcastReport report;
    Comparison comparison;
    comparison.prompt = prompt;
    std::vector<std::pair<std::size_t, int>> ready;
    for (int id : ids) {
        PromptTarget *target = lookup_(id);
        if (target == nullptr) {
            continue;
        }
        ComparisonRun run;
        run.label = target->targetLabel();
        run.agent = target->agentName();
        run.model = target->modelName();
        run.serial = target->targetSerial();
        const std::string reason = waiting(id) ? std::string(_("waiting")) : target->unready();
        if (reason.empty()) {
            run.status = "queued";
            ready.emplace_back(comparison.runs.size(), id);
        } else {
            run.status = "skipped";
            run.skipReason = reason;
        }
        comparison.runs.push_back(std::move(run));
    }
    std::vector<std::string *> labels;
    for (auto &run : comparison.runs) {
        labels.push_back(&run.label);
    }
    numberDuplicates(labels);
    for (const auto &run : comparison.runs) {
        if (run.status == "skipped") {
            report.skipped.push_back(run.label + " (" + run.skipReason + ")");
        }
    }
    if (ready.empty()) {
        return report; // nothing to remember
    }
    // Sending goes ahead even when the record cannot be written.
    report.error = store.save(comparison);
    for (const auto &item : ready) {
        const Entry entry{store, comparison.id, item.first, item.second, prompt};
        PromptTarget *target = lookup_(item.second);
        const bool chat = target != nullptr && target->agentName().empty();
        if (chat && sequential) {
            queue_.push_back(entry);
            ++report.queued;
        } else if (start(entry, false)) {
            ++report.sent;
        }
    }
    const int started = pump();
    report.sent += started;
    report.queued -= std::min(report.queued, started);
    return report;
}

bool Broadcaster::start(const Entry &entry, bool sequential) {
    PromptTarget *target = lookup_(entry.id);
    const std::string reason = target == nullptr ? std::string(_("window closed")) : target->unready();
    if (!reason.empty()) {
        skip(entry, reason);
        return false;
    }
    const bool chat = target->agentName().empty();
    const bool first = target->firstMessage();
    const std::string model = target->modelName();
    // Before sending: a chat may report the result at once.
    entry.store.update(entry.comparison, entry.run, [&](ComparisonRun &r) {
        r.status = chat ? "running" : "sent";
        r.firstMessage = first;
        r.model = model;
    });
    if (sequential) {
        busy_ = true;
    }
    const ComparisonStore store = entry.store;
    const std::string comparison = entry.comparison;
    const std::size_t index = entry.run;
    const bool sent = target->sendPrompt(entry.prompt, [this, store, comparison, index, sequential](
                                                           const RunOutcome &o) {
        store.update(comparison, index, [&o](ComparisonRun &r) {
            r.status = "done";
            if (!o.model.empty()) {
                r.model = o.model;
            }
            r.answer = o.answer;
            r.finishReason = o.finishReason;
            r.error = o.error;
            r.firstTextMs = o.firstTextMs;
            r.totalMs = o.totalMs;
            r.promptTokens = o.promptTokens;
            r.completionTokens = o.completionTokens;
        });
        if (sequential) {
            busy_ = false; // the next one starts in pump()
        }
    });
    if (!sent) {
        if (sequential) {
            busy_ = false;
        }
        skip(entry, _("not sent"));
    }
    return sent;
}

void Broadcaster::skip(const Entry &entry, const std::string &reason) {
    entry.store.update(entry.comparison, entry.run, [&reason](ComparisonRun &r) {
        r.status = "skipped";
        r.skipReason = reason;
    });
}

int Broadcaster::pump() {
    int started = 0;
    while (!busy_ && !queue_.empty()) {
        const Entry entry = queue_.front();
        queue_.pop_front();
        started += start(entry, true) ? 1 : 0;
    }
    return started;
}

void Broadcaster::cancelAll() {
    for (const auto &entry : queue_) {
        skip(entry, _("cancelled"));
    }
    queue_.clear();
}

void Broadcaster::cancel(int id) {
    for (auto it = queue_.begin(); it != queue_.end();) {
        if (it->id == id) {
            skip(*it, _("cancelled"));
            it = queue_.erase(it);
        } else {
            ++it;
        }
    }
}

bool Broadcaster::waiting(int id) const {
    return std::any_of(queue_.begin(), queue_.end(), [id](const Entry &e) { return e.id == id; });
}

} // namespace mcpracktui

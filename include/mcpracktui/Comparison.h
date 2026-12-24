#pragma once

#include "mcpracktui/PromptTarget.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Records of one prompt sent to several models and agents, and their rating.
// No Turbo Vision dependency.
namespace mcpracktui {

// Stored codes; verdictName() is what the user reads.
inline constexpr const char *kVerdictPass = "pass";
inline constexpr const char *kVerdictPartial = "partial";
inline constexpr const char *kVerdictFail = "fail";

// One window's part of a comparison.
struct ComparisonRun {
    std::string label;
    std::string agent;    // empty for a chat
    std::string model;    // measured for a chat, filled in by hand for an agent
    std::string settings; // by hand
    std::string status;   // "queued", "running", "sent", "done", "skipped"
    std::string serial;   // of the window, to read its screen later
    std::string answer;
    std::string screen;
    std::string finishReason;
    std::string error;
    std::string skipReason;
    std::string verdict; // kVerdict*, empty = not rated
    std::string note;
    bool firstMessage = false;
    long firstTextMs = -1;
    long totalMs = -1;
    int promptTokens = -1;
    int completionTokens = -1;
};

struct Comparison {
    std::string id; // file name, empty until saved
    std::string instance;
    std::string prompt;
    std::int64_t created = 0;
    std::vector<ComparisonRun> runs;
};

nlohmann::json toJson(const Comparison &comparison);
bool fromJson(const nlohmann::json &data, Comparison &comparison);

std::string verdictName(const std::string &verdict);
std::string statusName(const std::string &status);
std::string localTime(std::int64_t time);

// Runs of one kind, model or agent, and settings.
struct SummaryRow {
    bool chat = false;
    std::string subject;
    std::string settings;
    int attempts = 0;
    int pass = 0;
    int partial = 0;
    int fail = 0;
    int unrated = 0;
    long medianMs = -1; // complete chat answers only
};

std::vector<SummaryRow> summarize(const std::vector<Comparison> &comparisons);
std::string exportMarkdown(const std::vector<Comparison> &comparisons);
// One quoted cell which a spreadsheet cannot take for a formula.
std::string csvCell(std::string text);
// Cells cannot be taken for spreadsheet formulas.
std::string exportCsv(const std::vector<Comparison> &comparisons);

// ${XDG_DATA_HOME:-~/.local/share}/mcprack-tui/comparisons
std::string defaultComparisonDirectory();

// Comparisons of one mcprack instance, one private file each.
class ComparisonStore {
public:
    explicit ComparisonStore(const std::string &instanceUrl, const std::string &base = defaultComparisonDirectory());

    // Sets id and time. Empty = success.
    std::string save(Comparison &comparison) const;
    std::vector<Comparison> list() const; // newest first
    bool load(const std::string &id, Comparison &comparison) const;
    std::string remove(const std::string &id) const;
    // Changes one run of the stored comparison; nothing when it was deleted.
    std::string update(const std::string &id, std::size_t run,
                       const std::function<void(ComparisonRun &)> &change) const;

private:
    std::string path(const std::string &id) const;

    std::string instance_;
    std::string base_;
    std::string directory_;
};

// Windows with the same name get " (2)", " (3)", so that they can be told apart.
void numberDuplicates(std::vector<std::string *> labels);

struct BroadcastReport {
    int sent = 0;
    int queued = 0;
    std::vector<std::string> skipped; // "label (reason)"
    std::string error;                // the record could not be saved
};

// Sends one prompt to several targets and records it. With `sequential`, a
// chat gets it only after the previous one has answered, so that the models
// do not slow each other down.
class Broadcaster {
public:
    // Null when the window has been closed.
    using Lookup = std::function<PromptTarget *(int id)>;

    explicit Broadcaster(Lookup lookup) : lookup_(std::move(lookup)) {}

    BroadcastReport send(const ComparisonStore &store, const std::string &prompt, const std::vector<int> &ids,
                         bool sequential);
    // Starts the next waiting chat; returns how many were started.
    int pump();
    // Drops what waits for this window.
    void cancel(int id);
    void cancelAll();
    bool waiting(int id) const;

private:
    struct Entry {
        ComparisonStore store;
        std::string comparison;
        std::size_t run;
        int id;
        std::string prompt;
    };
    bool start(const Entry &entry, bool sequential);
    void skip(const Entry &entry, const std::string &reason);

    Lookup lookup_;
    std::deque<Entry> queue_;
    bool busy_ = false; // a sequential chat is answering
};

} // namespace mcpracktui

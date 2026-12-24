#pragma once

#include <string>
#include <utility>
#include <vector>

// Saved benchmark runs and the files a model produced. No Turbo Vision
// dependency.
namespace mcpracktui {

// ${XDG_DATA_HOME:-~/.local/share}/mcprack-tui/<kind>/<instance>
std::string instanceDirectory(const std::string &kind, const std::string &instanceUrl);

struct BenchRow {
    std::string model;
    std::string task;
    int rep = 0;
    std::string verdict;
    std::string note;
    std::string error;
    long firstTextMs = -1;
    long totalMs = -1;
    int promptTokens = -1;
    int completionTokens = -1;
};

struct BenchRun {
    std::string name; // of its directory: date and time
    std::string note; // about hardware and settings
    std::vector<BenchRow> rows;
    std::vector<std::pair<std::string, std::string>> tasks; // name, wording; empty for old runs
};

// Reads results.jsonl and run.json; false when there is no answer to read.
bool loadRun(const std::string &directory, BenchRun &run);
std::string runCsv(const BenchRun &run);
// Passed attempts and median time of each model and task, side by side.
std::string compareRuns(const BenchRun &before, const BenchRun &after);

struct Artifact {
    std::string name; // a plain file name
    std::string content;
};

// The fenced code blocks of an answer which are files.
std::vector<Artifact> extractArtifacts(const std::string &answer);
// A name safe to create in one directory.
std::string artifactName(const std::string &wanted, const std::string &extension);
// Never overwrites; `paths` gets what was written. Empty = success.
std::string saveArtifacts(const std::string &instanceUrl, const std::string &folder,
                          const std::vector<Artifact> &artifacts, std::vector<std::string> &paths);

} // namespace mcpracktui

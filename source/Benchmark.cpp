#include "mcpracktui/Benchmark.h"
#include "mcpracktui/BenchmarkWizard.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/FormDialog.h"
#include "mcpracktui/Results.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace mcpracktui {

namespace {

namespace fs = std::filesystem;

// Next to the binary for an uninstalled build, else installed.
std::string programDirectory() {
    for (const char *relative : {"/benchmark", "/../share/mcprack-tui/benchmark"}) {
        const std::string dir = executableDir() + relative;
        std::error_code ec;
        if (fs::is_regular_file(dir + "/bench.py", ec)) {
            return dir;
        }
    }
    return {};
}

} // namespace

bool prepareBenchmark(const ApiClient &client, Agent &job) {
    const std::string dir = programDirectory();
    if (dir.empty()) {
        showError(_("The benchmark program is not installed."));
        return false;
    }
    ApiResponse response;
    if (!callApi(client, {"GET", "/me/llm/models", nullptr, false}, &response)) {
        return false;
    }
    std::vector<std::string> models;
    if (response.data.is_array()) {
        for (const auto &item : response.data) {
            const std::string id = jsonToString(jsonAt(item, "id"));
            if (!id.empty() && id.find('\n') == std::string::npos) {
                models.push_back(id);
            }
        }
    }
    if (models.empty()) {
        showInfo(_("No model is available."));
        return false;
    }
    std::vector<std::string> tasks, titles;
    std::ifstream list(dir + "/tasks.list");
    for (std::string line; std::getline(list, line);) {
        const std::size_t tab = line.find('\t');
        if (tab != std::string::npos) {
            tasks.push_back(line.substr(0, tab));
            titles.push_back(gettext(line.c_str() + tab + 1));
        }
    }
    if (tasks.empty()) {
        showError(_("The benchmark program is not installed."));
        return false;
    }

    // Filled in with the note of the last run: it seldom changes.
    BenchmarkChoice choice;
    const std::vector<std::string> earlier = benchmarkRuns(client.settings().url);
    BenchRun last;
    if (!earlier.empty() && loadRun(instanceDirectory("benchmarks", client.settings().url) + "/" + earlier.front(), last)) {
        choice.note = last.note;
    }
    if (!runBenchmarkWizard(models, titles, choice)) {
        return false;
    }
    const auto joined = [](const std::vector<std::string> &values, const std::vector<int> &chosen) {
        std::string out;
        for (const int i : chosen) {
            out += (out.empty() ? "" : "\n") + values[static_cast<std::size_t>(i)];
        }
        return out;
    };

    job = {"benchmark", dir + "/bench.py", _("Model benchmark")};
    job.prompted = false;
    job.environment = {{"MCPRACK_BENCH_URL", client.settings().url},
                       {"MCPRACK_BENCH_TOKEN", client.settings().token},
                       {"MCPRACK_BENCH_MODELS", joined(models, choice.models)},
                       {"MCPRACK_BENCH_TASKS", joined(tasks, choice.tasks)},
                       {"MCPRACK_BENCH_REPEAT", std::to_string(choice.repeat)},
                       {"MCPRACK_BENCH_NOTE", choice.note},
                       {"MCPRACK_BENCH_LOCALEDIR", localeDir()}};
    return true;
}

std::vector<std::string> benchmarkRuns(const std::string &instanceUrl) {
    const fs::path directory = instanceDirectory("benchmarks", instanceUrl);
    std::vector<std::string> runs;
    std::error_code ec;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code missing;
        if (fs::is_regular_file(it->path() / "report.md", missing)) {
            runs.push_back(it->path().filename().string());
        }
    }
    std::sort(runs.rbegin(), runs.rend());
    return runs;
}

void showBenchmarkResults(const ApiClient &client) {
    const std::string url = client.settings().url;
    const std::vector<std::string> runs = benchmarkRuns(url);
    if (runs.empty()) {
        showInfo(_("No benchmark has been run against this instance."));
        return;
    }
    const int at = pickIndex(runs, _("Benchmark results"));
    if (at < 0) {
        return;
    }
    std::ifstream in(instanceDirectory("benchmarks", url) + "/" + runs[static_cast<std::size_t>(at)] + "/report.md");
    const std::string report{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    showSavable(_("Benchmark results"), report, report,
                "benchmark-" + runs[static_cast<std::size_t>(at)] + ".md");
}

void showBenchmarkComparison(const ApiClient &client) {
    const std::string url = client.settings().url;
    std::vector<std::string> runs = benchmarkRuns(url);
    if (runs.size() < 2) {
        showInfo(_("Two saved runs are needed."));
        return;
    }
    const int older = pickIndex(runs, _("Earlier run"), 1);
    if (older < 0) {
        return;
    }
    const std::string first = runs[static_cast<std::size_t>(older)];
    runs.erase(runs.begin() + older);
    const int newer = pickIndex(runs, _("Later run"), 0);
    if (newer < 0) {
        return;
    }
    const std::string base = instanceDirectory("benchmarks", url) + "/";
    BenchRun before, after;
    if (!loadRun(base + first, before) || !loadRun(base + runs[static_cast<std::size_t>(newer)], after)) {
        showError(_("The run could not be read."));
        return;
    }
    const std::string text = compareRuns(before, after);
    showSavable(_("Comparison of two runs"), text, text, "comparison-" + before.name + "-" + after.name + ".txt");
}

} // namespace mcpracktui

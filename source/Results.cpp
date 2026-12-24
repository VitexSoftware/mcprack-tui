#include "mcpracktui/Results.h"
#include "mcpracktui/Comparison.h"
#include "mcpracktui/Util.h"
#include "mcpracktui/i18n.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace mcpracktui {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxArtifacts = 20;

std::string seconds(long ms) {
    if (ms < 0) {
        return "-";
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.0f s", static_cast<double>(ms) / 1000);
    return buffer;
}

struct Cell {
    int attempts = 0;
    int pass = 0;
    long medianMs = -1;
};

Cell cellOf(const BenchRun &run, const std::string &model, const std::string &task) {
    Cell cell;
    std::vector<long> times;
    for (const auto &r : run.rows) {
        if (r.model != model || r.task != task) {
            continue;
        }
        ++cell.attempts;
        cell.pass += r.verdict == kVerdictPass;
        if (r.error.empty() && r.totalMs >= 0) {
            times.push_back(r.totalMs);
        }
    }
    std::sort(times.begin(), times.end());
    if (!times.empty()) {
        cell.medianMs = times[times.size() / 2];
    }
    return cell;
}

void addUnique(std::vector<std::string> &list, const std::string &value) {
    if (std::find(list.begin(), list.end(), value) == list.end()) {
        list.push_back(value);
    }
}

std::string wording(const BenchRun &run, const std::string &task) {
    for (const auto &t : run.tasks) {
        if (t.first == task) {
            return t.second;
        }
    }
    return {};
}

const char *extensionOf(const std::string &language) {
    static const std::pair<const char *, const char *> known[] = {
        {"svg", "svg"},   {"csv", "csv"},       {"tsv", "tsv"},  {"json", "json"}, {"html", "html"},
        {"xml", "xml"},   {"markdown", "md"},   {"md", "md"},    {"yaml", "yaml"}, {"yml", "yaml"},
        {"python", "py"}, {"py", "py"},         {"sh", "sh"},    {"bash", "sh"},   {"sql", "sql"},
        {"dot", "dot"},   {"mermaid", "mmd"},   {"text", "txt"}, {"txt", "txt"},   {"gnuplot", "gp"}};
    for (const auto &entry : known) {
        if (language == entry.first) {
            return entry.second;
        }
    }
    return "";
}

// The last word of the line which looks like "name.ext".
std::string fileNameIn(const std::string &line) {
    std::istringstream words(line);
    std::string found;
    for (std::string word; words >> word;) {
        const auto first = word.find_first_not_of("`*_\"'([:=");
        const auto last = word.find_last_not_of("`*_\"')]:,.");
        if (first == std::string::npos || last == std::string::npos || last < first) {
            continue;
        }
        word = word.substr(first, last - first + 1);
        if (word.rfind("filename=", 0) == 0 || word.rfind("file=", 0) == 0) {
            word = word.substr(word.find('=') + 1);
        }
        const auto dot = word.rfind('.');
        if (dot != std::string::npos && dot > 0 && *extensionOf(word.substr(dot + 1)) != '\0') {
            found = word;
        }
    }
    return found;
}

} // namespace

std::string instanceDirectory(const std::string &kind, const std::string &instanceUrl) {
    const char *xdg = std::getenv("XDG_DATA_HOME");
    const std::string base = (xdg != nullptr && xdg[0] == '/') ? xdg : expandHome("~/.local/share");
    return base + "/mcprack-tui/" + kind + "/" + urlEncode(instanceUrl);
}

bool loadRun(const std::string &directory, BenchRun &run) {
    run = {};
    run.name = fs::path(directory).filename().string();
    std::ifstream in(directory + "/results.jsonl");
    for (std::string line; std::getline(in, line);) {
        const auto data = nlohmann::json::parse(line, nullptr, false);
        if (!data.is_object()) {
            continue; // a line being written
        }
        BenchRow r;
        r.model = jsonToString(jsonAt(data, "model"));
        r.task = jsonToString(jsonAt(data, "task"));
        r.rep = jsonToInt(data, "rep");
        r.verdict = jsonToString(jsonAt(data, "verdict"));
        r.note = jsonToString(jsonAt(data, "note"));
        r.error = jsonToString(jsonAt(data, "error"));
        r.firstTextMs = jsonToInt(data, "first_text_ms", -1);
        r.totalMs = jsonToInt(data, "total_ms", -1);
        r.promptTokens = jsonToInt(data, "prompt_tokens", -1);
        r.completionTokens = jsonToInt(data, "completion_tokens", -1);
        run.rows.push_back(std::move(r));
    }
    std::ifstream meta(directory + "/run.json");
    const auto data = nlohmann::json::parse(meta, nullptr, false);
    if (data.is_object()) {
        run.note = jsonToString(jsonAt(data, "note"));
        const auto tasks = jsonAt(data, "tasks");
        if (tasks.is_array()) {
            for (const auto &t : tasks) {
                run.tasks.emplace_back(jsonToString(jsonAt(t, "name")), jsonToString(jsonAt(t, "prompt")));
            }
        }
    }
    return !run.rows.empty();
}

std::string runCsv(const BenchRun &run) {
    std::string out = "model,task,attempt,verdict,note,first_text_s,total_s,prompt_tokens,completion_tokens,error\r\n";
    const auto number = [](long value, double scale) {
        if (value < 0) {
            return std::string();
        }
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, scale > 1 ? "%.1f" : "%.0f", static_cast<double>(value) / scale);
        std::string text = buffer;
        std::replace(text.begin(), text.end(), ',', '.'); // whatever the locale says
        return text;
    };
    for (const auto &r : run.rows) {
        const std::string cells[] = {r.model,
                                     r.task,
                                     std::to_string(r.rep),
                                     r.verdict,
                                     r.note,
                                     number(r.firstTextMs, 1000),
                                     number(r.totalMs, 1000),
                                     number(r.promptTokens, 1),
                                     number(r.completionTokens, 1),
                                     r.error};
        std::string row;
        for (const auto &value : cells) {
            row += (row.empty() ? "" : ",") + csvCell(value);
        }
        out += row + "\r\n";
    }
    return out;
}

std::string compareRuns(const BenchRun &before, const BenchRun &after) {
    std::string out;
    const auto head = [&out](const char *name, const BenchRun &run) {
        out += std::string(name) + ": " + sanitize(run.name) +
               (run.note.empty() ? "" : " - " + sanitize(run.note)) + "\n";
    };
    head("A", before);
    head("B", after);

    std::vector<std::string> models, tasks;
    for (const auto *run : {&before, &after}) {
        for (const auto &r : run->rows) {
            addUnique(models, r.model);
            addUnique(tasks, r.task);
        }
    }
    for (const auto &task : tasks) {
        const std::string a = wording(before, task);
        const std::string b = wording(after, task);
        if (a.empty() || b.empty()) {
            out += "! " + sanitize(task) + ": " + _("the wording of the task was not stored, it may differ") + "\n";
        } else if (a != b) {
            out += "! " + sanitize(task) + ": " + _("the wording of the task has changed, do not compare") + "\n";
        }
    }

    for (const auto &model : models) {
        out += "\n" + sanitize(model) + "\n";
        for (const auto &task : tasks) {
            const Cell a = cellOf(before, model, task);
            const Cell b = cellOf(after, model, task);
            if (a.attempts == 0 && b.attempts == 0) {
                continue;
            }
            const auto passed = [](const Cell &c) {
                return c.attempts == 0 ? std::string("-") : std::to_string(c.pass) + "/" + std::to_string(c.attempts);
            };
            std::string mark;
            if (a.attempts > 0 && b.attempts > 0) {
                // Shares, because the runs may repeat a task differently.
                const int diff = b.pass * a.attempts - a.pass * b.attempts;
                mark = diff > 0 ? _("better") : diff < 0 ? _("worse") : "";
            }
            std::string label = sanitize(task);
            label.resize(std::max<std::size_t>(label.size(), 10), ' ');
            out += "  " + label + " " + passed(a) + " -> " + passed(b) + "   " +
                   seconds(a.medianMs) + " -> " + seconds(b.medianMs) + (mark.empty() ? "" : "   " + mark) + "\n";
        }
    }
    return out;
}

std::string artifactName(const std::string &wanted, const std::string &extension) {
    const std::string base = wanted.substr(wanted.find_last_of("/\\") + 1);
    std::string name;
    for (const char c : base) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                           c == '_' || c == '-';
        if (plain) {
            name += c;
        } else if (name.empty() || name.back() != '-') {
            name += '-';
        }
    }
    name.erase(0, name.find_first_not_of(".-")); // no hidden files, no options
    if (name.size() > 80) {
        name.erase(0, name.size() - 80);
        name.erase(0, name.find_first_not_of(".-"));
    }
    if (name.find('.') == std::string::npos) {
        name = (name.empty() ? std::string("file") : name) + "." + extension;
    }
    return name;
}

std::vector<Artifact> extractArtifacts(const std::string &answer) {
    std::vector<Artifact> found;
    std::istringstream in(answer);
    std::string before; // the last line with text outside a block
    for (std::string line; std::getline(in, line) && found.size() < kMaxArtifacts;) {
        const std::string opening = trim(line);
        if (opening.rfind("```", 0) != 0 && opening.rfind("~~~", 0) != 0) {
            if (!opening.empty()) {
                before = opening;
            }
            continue;
        }
        const std::size_t length = opening.find_first_not_of(opening[0]);
        const std::string fence = opening.substr(0, length);
        const std::string info = length == std::string::npos ? "" : trim(opening.substr(length));
        std::string language = info.substr(0, info.find_first_of(" \t{:"));
        std::transform(language.begin(), language.end(), language.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::string content;
        bool closed = false;
        while (std::getline(in, line)) {
            const std::string end = trim(line);
            if (end.rfind(fence, 0) == 0 && end.find_first_not_of(fence[0]) == std::string::npos) {
                closed = true;
                break;
            }
            content += line + "\n";
        }
        std::string name = fileNameIn(info);
        if (name.empty()) {
            name = fileNameIn(before);
        }
        std::string extension = extensionOf(language);
        if (extension.empty() && trim(content).rfind("<svg", 0) == 0) {
            extension = "svg";
        }
        before.clear();
        // A block cut off in the middle is not a file.
        if (!closed || content.empty() || (name.empty() && extension.empty())) {
            continue;
        }
        if (extension.empty()) {
            extension = "txt";
        }
        if (name.empty()) {
            name = "file-" + std::to_string(found.size() + 1) + "." + extension;
        }
        found.push_back({artifactName(name, extension), std::move(content)});
    }
    return found;
}

std::string saveArtifacts(const std::string &instanceUrl, const std::string &folder,
                          const std::vector<Artifact> &artifacts, std::vector<std::string> &paths) {
    paths.clear();
    const std::string instance = instanceDirectory("artifacts", instanceUrl);
    if (folder.empty() || folder[0] == '.' || folder.find('/') != std::string::npos) {
        return "invalid folder name";
    }
    const std::string directory = instance + "/" + folder;
    const std::string error =
        makePrivateDirectories(fs::path(instance).parent_path().string(), instance);
    if (!error.empty()) {
        return error;
    }
    std::error_code ec;
    fs::create_directory(directory, ec);
    if (!ec) {
        fs::permissions(directory, fs::perms::owner_all, ec);
    }
    if (ec) {
        return ec.message();
    }
    for (const auto &artifact : artifacts) {
        const std::string name = artifactName(artifact.name, "txt");
        const std::size_t dot = name.rfind('.');
        std::string path = directory + "/" + name;
        for (int i = 2; fs::exists(fs::symlink_status(path, ec)); ++i) {
            path = directory + "/" + name.substr(0, dot) + "-" + std::to_string(i) + name.substr(dot);
        }
        const std::string failed = writePrivateFile(path, artifact.content);
        if (!failed.empty()) {
            return failed;
        }
        paths.push_back(path);
    }
    return {};
}

} // namespace mcpracktui

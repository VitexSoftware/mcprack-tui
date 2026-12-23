#include "mcpracktui/AgentTools.h"
#include "mcpracktui/i18n.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <unistd.h>

namespace mcpracktui {

namespace {

struct Known {
    const char *name;
    const char *label;
};

constexpr Known kAgents[] = {{"cline", "Cline"}, {"hermes", "Hermes"}, {"claude", "Claude Code"}, {"codex", "Codex"}, {"omp", "omp"}};

std::string findProgram(const std::string &pathVariable, const std::string &name) {
    std::size_t start = 0;
    while (start <= pathVariable.size()) {
        const std::size_t end = std::min(pathVariable.find(':', start), pathVariable.size());
        const std::string dir = pathVariable.substr(start, end - start);
        start = end + 1;
        if (dir.empty() || dir[0] != '/') {
            continue; // never run something from the current directory
        }
        const std::string file = dir + "/" + name;
        std::error_code ec;
        if (std::filesystem::is_regular_file(file, ec) && ::access(file.c_str(), X_OK) == 0) {
            return file;
        }
    }
    return {};
}

} // namespace

std::vector<Agent> findAgents(const std::string &pathVariable) {
    std::vector<Agent> found;
    for (const Known &agent : kAgents) {
        const std::string path = findProgram(pathVariable, agent.name);
        if (!path.empty()) {
            found.push_back({agent.name, path, agent.label});
        }
    }
    return found;
}

void runAgentLauncher() {
    const char *value = std::getenv(kAgentVariable);
    if (value == nullptr) {
        return;
    }
    const std::string agent = value;
    if (const char *shell = std::getenv(kAgentShellVariable)) {
        ::setenv("SHELL", shell, 1);
    } else {
        ::unsetenv("SHELL");
    }
    ::unsetenv(kAgentVariable);
    ::unsetenv(kAgentShellVariable);
    ::unsetenv("MCPRACK_TOKEN");
    // Among them the other terminals' masters, which would keep those agents
    // alive after their windows are gone.
    const long limit = ::sysconf(_SC_OPEN_MAX);
    for (int fd = STDERR_FILENO + 1; fd < (limit > 0 && limit < 65536 ? limit : 65536); ++fd) {
        ::close(fd);
    }
    char *const args[] = {const_cast<char *>(agent.c_str()), nullptr};
    ::execv(agent.c_str(), args);
    std::fprintf(stderr, "mcprack-tui: %s %s: %s\n", _("cannot run"), agent.c_str(), std::strerror(errno));
    std::_Exit(127);
}

} // namespace mcpracktui

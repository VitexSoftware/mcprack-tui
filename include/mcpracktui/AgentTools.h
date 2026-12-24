#pragma once

#include <string>
#include <utility>
#include <vector>

namespace mcpracktui {

// A coding agent that can run in a terminal window.
struct Agent {
    std::string name; // the program
    std::string path;
    std::string label;
    // Added to the program's environment.
    std::vector<std::pair<std::string, std::string>> environment = {};
    bool prompted = true; // takes the shared prompt
};

// The known agents found in the absolute directories of PATH.
std::vector<Agent> findAgents(const std::string &pathVariable);

// The terminal widget can only start $SHELL without arguments. It is therefore
// pointed back at this program, and these variables say what to run instead.
inline constexpr const char *kAgentVariable = "MCPRACK_TUI_AGENT";
inline constexpr const char *kAgentShellVariable = "MCPRACK_TUI_SHELL";

// Call first in main(). Returns at once unless this process was started for a
// terminal window; otherwise restores the environment, drops the API token and
// inherited descriptors and becomes the agent.
void runAgentLauncher();

} // namespace mcpracktui

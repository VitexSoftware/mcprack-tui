#pragma once

#include "mcpracktui/SyncTools.h"

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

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

// The tool that writes the configuration of `agent`, null when it is not installed.
const SyncTool *syncToolFor(const Agent &agent, const std::vector<SyncTool> &tools);

// `me` is the data of GET /me/agent. True when the MCP servers would refuse the
// token that the synchronisation gives to `agent`. An mcprack which does not say
// is taken to accept it.
bool relayRefuses(const Agent &agent, const nlohmann::json &me);

// The terminal widget can only start $SHELL without arguments. It is therefore
// pointed back at this program, and these variables say what to run instead.
inline constexpr const char *kAgentVariable = "MCPRACK_TUI_AGENT";
inline constexpr const char *kAgentShellVariable = "MCPRACK_TUI_SHELL";

// Call first in main(). Returns at once unless this process was started for a
// terminal window; otherwise restores the environment, drops the API token and
// inherited descriptors and becomes the agent.
void runAgentLauncher();

} // namespace mcpracktui

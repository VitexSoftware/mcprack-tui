#pragma once

#include "mcpracktui/ApiClient.h"

#include <string>
#include <utility>
#include <vector>

namespace mcpracktui {

// Results to be worked on by a chat or an agent, copied into a new directory
// where the model's files belong too.
struct Handover {
    int target = -1;
    std::string folder;    // its name below artifacts/<instance>
    std::string directory; // its full path
    std::string instruction;
    std::string report; // Markdown
    std::string csv;
};

// Asks for the results, the window and what to do; false when cancelled.
bool prepareHandover(const ApiClient &client, const std::vector<std::pair<int, std::string>> &targets,
                     Handover &handover);
// An agent reads and writes files; a chat only gets and returns text.
std::string agentPrompt(const Handover &handover);
std::string chatPrompt(const Handover &handover);

// Lets the user read the files which models produced.
void showSavedFiles(const ApiClient &client);

} // namespace mcpracktui

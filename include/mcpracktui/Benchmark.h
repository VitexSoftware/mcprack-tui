#pragma once

#include "mcpracktui/AgentTools.h"
#include "mcpracktui/ApiClient.h"

#include <string>
#include <vector>

namespace mcpracktui {

// Asks for models, tasks and repetitions and describes the program which then
// runs the benchmark in a terminal window. False when cancelled or impossible.
bool prepareBenchmark(const ApiClient &client, Agent &job);

// Names of the saved runs of this instance, the newest first.
std::vector<std::string> benchmarkRuns(const std::string &instanceUrl);
// Two chosen runs side by side.
void showBenchmarkComparison(const ApiClient &client);

// The saved reports of this instance.
void showBenchmarkResults(const ApiClient &client);

} // namespace mcpracktui

#pragma once

#include <string>
#include <vector>

namespace mcpracktui {

struct BenchmarkChoice {
    std::vector<int> models; // indices into the offered lists
    std::vector<int> tasks;
    int repeat = 3;
    std::string note; // in: the note offered, out: the one entered
};

// One dialog with the steps in its header and Back/Next buttons; false when
// cancelled.
bool runBenchmarkWizard(const std::vector<std::string> &models, const std::vector<std::string> &tasks,
                        BenchmarkChoice &choice);

} // namespace mcpracktui

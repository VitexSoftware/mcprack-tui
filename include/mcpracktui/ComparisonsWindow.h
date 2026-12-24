#pragma once

#include "mcpracktui/Comparison.h"

#include <functional>
#include <string>

namespace mcpracktui {

// The text now visible in the agent window of this serial; empty when closed.
using ScreenReader = std::function<std::string(const std::string &serial)>;

// Recorded shared prompts: rating, summary, export. Modal.
void showComparisons(const ComparisonStore &store, const ScreenReader &screen);

} // namespace mcpracktui

#pragma once

#include "mcpracktui/TV.h"

#include <string>

namespace mcpracktui {

// Shortcuts on the left, the running request in the middle, and - always
// visible - the instance this window controls on the right.
class AppStatusLine : public TStatusLine {
public:
    AppStatusLine(const TRect &bounds, TStatusDef &defs) noexcept : TStatusLine(bounds, defs) {}

    void draw() override;
    void setInstance(const std::string &instance);
    void setActivity(const std::string &activity);

private:
    std::string instance_;
    std::string activity_;
};

} // namespace mcpracktui

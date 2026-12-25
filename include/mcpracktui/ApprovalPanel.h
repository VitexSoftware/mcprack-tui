#pragma once

#include "mcpracktui/TV.h"

#include <string>
#include <vector>

namespace mcpracktui {

// The tool call a chat waits to be allowed to run, in a framed block of a
// colour of its own, so that the question cannot be overlooked.
class ApprovalPanel : public TView {
public:
    explicit ApprovalPanel(const TRect &bounds) : TView(bounds) {}

    // `elsewhere`: the call can be read in full outside of the panel too.
    void set(const std::string &name, const std::string &arguments, bool destructive, bool elsewhere);
    // Whether the panel, as large as it is, shows all of the call.
    bool showsAll() const;
    void draw() override;

private:
    bool framed() const;
    std::vector<std::string> lines() const;

    std::string name_;
    std::string arguments_;
    bool destructive_ = false;
    bool elsewhere_ = true;
};

} // namespace mcpracktui

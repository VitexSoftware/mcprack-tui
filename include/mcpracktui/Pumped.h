#pragma once

namespace mcpracktui {

// A window with work in the background; McprackApp::idle() drives it.
class Pumped {
public:
    virtual ~Pumped() = default;
    virtual void pump() = 0;
};

} // namespace mcpracktui

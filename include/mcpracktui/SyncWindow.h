#pragma once

#include "mcpracktui/Pumped.h"
#include "mcpracktui/SimpleListViewer.h"
#include "mcpracktui/SyncTools.h"

#include <string>

namespace mcpracktui {

// Output and result of one synchronisation. Closing it stops the tool.
class SyncWindow : public TWindow, public Pumped {
public:
    SyncWindow(const TRect &bounds, const SyncTool &tool);

    // Empty = the tool is running.
    std::string start(const SyncTool &tool, const SyncProcess::Environment &environment);
    bool running() const { return process_.running(); }

    void pump() override;
    void handleEvent(TEvent &event) override;
    void draw() override;
    void changeBounds(const TRect &bounds) override;
    TColorAttr mapColor(uchar index) override;

private:
    void showOutput();

    SyncProcess process_;
    SimpleListViewer *list_ = nullptr;
    bool stopped_ = false;
};

} // namespace mcpracktui

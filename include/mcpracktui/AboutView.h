#pragma once

#include "mcpracktui/Dialogs.h"
#include "mcpracktui/SimpleListViewer.h"

namespace mcpracktui {

class AboutView : public AppDialog {
public:
    AboutView();
    void handleEvent(TEvent &event) override;

private:
    SimpleListViewer *links_;
};

} // namespace mcpracktui

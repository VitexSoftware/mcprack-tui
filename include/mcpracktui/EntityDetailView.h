#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/EntityRegistry.h"
#include "mcpracktui/SimpleListViewer.h"

#include <nlohmann/json.hpp>

namespace mcpracktui {

class EntityDetailView : public AppDialog {
public:
    EntityDetailView(ApiClient &client, const EntityDef &def, nlohmann::json row);

    void handleEvent(TEvent &event) override;

private:
    // False when the record cannot be read (any more).
    bool reload();
    void show();

    ApiClient &client_;
    EntityDef def_;
    nlohmann::json row_;
    SimpleListViewer *fields_ = nullptr;
};

} // namespace mcpracktui

#pragma once

#include "mcpracktui/TV.h"
#include "mcpracktui/ApiClient.h"
#include "mcpracktui/EntityRegistry.h"
#include "mcpracktui/SimpleListViewer.h"

#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcpracktui {

class EntityListView : public TWindow {
public:
    EntityListView(const TRect &bounds, ApiClient &client, AsyncApiQueue &queue, const EntityDef &def);

    void handleEvent(TEvent &event) override;
    void draw() override;
    void changeBounds(const TRect &bounds) override;
    TColorAttr mapColor(uchar index) override;

    void refresh();

private:
    bool handleKey(const KeyDownEvent &key);
    void applyResponse(const ApiResponse &response);
    void showRows();
    void turnPage(int delta);
    void openActions();
    void openChat();
    nlohmann::json selectedRow() const;

    ApiClient &client_;
    AsyncApiQueue &queue_;
    EntityDef def_;
    SimpleListViewer *list_ = nullptr;
    TInputLine *filterInput_ = nullptr;
    std::vector<nlohmann::json> rows_;    // as loaded
    std::vector<std::size_t> visible_;    // indexes of the rows that pass the filter
    std::vector<std::size_t> switchAt_;   // current value of every ListSwitch
    std::string filter_;
    std::string error_;
    int page_ = 1;
    int pages_ = 1;
    int total_ = 0;
    bool loading_ = false;
    // Expires with the window, so a late answer is dropped.
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

} // namespace mcpracktui

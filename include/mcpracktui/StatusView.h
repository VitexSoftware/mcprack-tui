#pragma once

#include "mcpracktui/ApiClient.h"
#include "mcpracktui/Dialogs.h"
#include "mcpracktui/SimpleListViewer.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mcpracktui {

// Overview of the instance and the signed-in user, filled in as answers arrive.
class StatusView : public AppDialog {
public:
    // `onUser` gets the answer of /me.
    StatusView(ApiClient &client, AsyncApiQueue &queue, std::function<void(const ApiResponse &)> onUser);

    void handleEvent(TEvent &event) override;

private:
    void reload();
    void set(std::size_t line, const std::string &value);
    void ask(ApiRequest request, std::function<void(const ApiResponse &)> done);
    void show();

    ApiClient &client_;
    AsyncApiQueue &queue_;
    std::function<void(const ApiResponse &)> onUser_;
    SimpleListViewer *list_ = nullptr;
    std::vector<std::pair<std::string, std::string>> lines_;
    std::shared_ptr<int> alive_; // replaced by every reload, dropping old answers
};

} // namespace mcpracktui

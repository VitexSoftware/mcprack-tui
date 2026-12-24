#pragma once

#include "mcpracktui/TV.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace mcpracktui {

// Scrolling check boxes over a list that changes, with an optional first box
// switching all of them. New items start checked.
class CheckList : public TView {
public:
    CheckList(const TRect &bounds, const std::string &master);

    void setItems(std::vector<std::pair<int, std::string>> items);
    std::vector<int> checkedIds() const; // in the order shown

    void draw() override;
    void handleEvent(TEvent &event) override;
    void setState(ushort state, Boolean enable) override;
    void changeBounds(const TRect &bounds) override;

private:
    int rows() const; // the master box included
    bool allChecked() const;
    void toggle(int row);
    void moveTo(int row);

    std::string master_;
    std::vector<std::pair<int, std::string>> items_;
    std::set<int> unchecked_;
    int focused_ = 0;
    int top_ = 0; // first item shown under the master box
};

} // namespace mcpracktui

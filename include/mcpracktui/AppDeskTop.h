#pragma once

#include "mcpracktui/TV.h"

namespace mcpracktui {

// The usual dithered background with the looper caterpillar of the mcprack logo
// in the middle. A desktop too small for the whole picture shows only the dither.
class AppBackground : public TBackground {
public:
    using TBackground::TBackground;
    void draw() override;
};

class AppDeskTop : public TDeskTop {
public:
    explicit AppDeskTop(const TRect &bounds);

private:
    static TBackground *createAppBackground(TRect bounds);
};

} // namespace mcpracktui

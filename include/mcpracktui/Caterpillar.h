#pragma once

#include <chrono>
#include <random>
#include <string>

namespace mcpracktui {

// The looper caterpillar of the web chat in one row of text, without any Turbo
// Vision dependency. It crawls to and fro while an answer is awaited, rests now
// and then and bounces when the answer has arrived. The caller gives the time.
class Caterpillar {
public:
    using Time = std::chrono::steady_clock::time_point;

    // Narrower rows stay empty.
    static constexpr int kMinWidth = 8;

    // `plain` draws with characters every console font has.
    explicit Caterpillar(unsigned seed, bool plain = false);

    void start(Time now);
    // Bounces for a moment and then disappears.
    void complete(Time now);
    void stop();
    bool active() const { return mode_ != Mode::Hidden; }

    // The row at `now`: UTF-8, at most `width` cells, without trailing blanks.
    // The time passes even when nothing fits.
    std::string frame(Time now, int width);

private:
    enum class Mode { Hidden, Crawling, Resting, Celebrating };

    void advance(Time now, int width);
    // Keeps the next stride within the row, turning round in place if needed.
    void confine(int width);

    std::minstd_rand random_;
    bool plain_;
    Mode mode_ = Mode::Hidden;
    Time last_{};
    int left_ = 0; // first cell of the stretched out body
    bool forward_ = true;
    int phase_ = 0;   // ms of the current stride, rest or celebration
    int crawled_ = 0; // ms since the last rest
    int restFor_ = 0;
    int restKind_ = 0;
};

} // namespace mcpracktui

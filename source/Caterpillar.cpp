#include "mcpracktui/Caterpillar.h"

#include <algorithm>

namespace mcpracktui {

namespace {

constexpr int kStride = 1050;    // ms, as on the web
constexpr int kStep = 2;         // cells gained by a stride
constexpr int kLength = 5;       // cells of the stretched out body
constexpr int kRestAfter = 5000; // ms of crawling
constexpr int kCelebration = 1100;
constexpr int kBounce = 250;
constexpr int kLongestGap = 200; // ms; a stalled program does not make it jump

enum Pose { Stretched, Pulling, Looped };

} // namespace

Caterpillar::Caterpillar(unsigned seed, bool plain) : random_(seed), plain_(plain) {}

void Caterpillar::start(Time now) {
    mode_ = Mode::Crawling;
    last_ = now;
    phase_ = 0;
    crawled_ = 0;
}

void Caterpillar::complete(Time now) {
    if (mode_ == Mode::Hidden) {
        return;
    }
    mode_ = Mode::Celebrating;
    last_ = now;
    phase_ = 0;
}

void Caterpillar::stop() { mode_ = Mode::Hidden; }

void Caterpillar::confine(int width) {
    if (width < kMinWidth) {
        return;
    }
    left_ = std::max(0, std::min(left_, width - kLength));
    const bool fits = forward_ ? left_ + kLength + kStep <= width : left_ >= kStep;
    if (!fits) {
        forward_ = !forward_;
    }
}

void Caterpillar::advance(Time now, int width) {
    const auto gap = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_).count();
    const int delta = static_cast<int>(std::max<long long>(0, std::min<long long>(gap, kLongestGap)));
    if (delta == 0) {
        return;
    }
    last_ = now;
    phase_ += delta;
    switch (mode_) {
    case Mode::Crawling:
        crawled_ += delta;
        if (phase_ < kStride) {
            break;
        }
        phase_ -= kStride;
        if (width >= kMinWidth) {
            left_ += forward_ ? kStep : -kStep;
            confine(width);
        }
        // Only between strides, when the body is stretched out.
        if (crawled_ >= kRestAfter) {
            mode_ = Mode::Resting;
            phase_ = 0;
            restFor_ = std::uniform_int_distribution<int>(2600, 5000)(random_);
            restKind_ = std::uniform_int_distribution<int>(0, 2)(random_);
        }
        break;
    case Mode::Resting:
        if (phase_ >= restFor_) {
            mode_ = Mode::Crawling;
            phase_ = 0;
            crawled_ = 0;
        }
        break;
    case Mode::Celebrating:
        if (phase_ >= kCelebration) {
            mode_ = Mode::Hidden;
        }
        break;
    case Mode::Hidden:
        break;
    }
}

std::string Caterpillar::frame(Time now, int width) {
    if (mode_ == Mode::Hidden) {
        return {};
    }
    confine(width);
    advance(now, width);
    if (mode_ == Mode::Hidden || width < kMinWidth) {
        return {};
    }

    Pose pose = Stretched;
    int shift = 0; // cells the drawn body starts ahead of left_
    if (mode_ == Mode::Crawling) {
        const int percent = phase_ * 100 / kStride;
        if (percent >= 90) {
            shift = kStep;
        } else if (percent >= 65) {
            pose = Pulling; // the front end reaches forward
            shift = forward_ ? kStep : -1;
        } else if (percent >= 45) {
            pose = Looped;
            shift = forward_ ? kStep : 0;
        } else if (percent >= 20) {
            pose = Pulling; // the rear is pulled up
            shift = forward_ ? 1 : 0;
        }
        if (percent >= 90 && !forward_) {
            shift = -kStep;
        }
    } else if (mode_ == Mode::Celebrating && (phase_ / kBounce) % 2 == 0) {
        pose = Looped;
        shift = 1;
    }

    const std::string body = plain_ ? "_" : "▂";
    const std::string loop = "Ω";
    const std::string head = plain_ ? "o" : "●";
    // From the tail to the head.
    std::string cells[kLength];
    int count = 0;
    if (pose == Stretched) {
        for (int i = 0; i < kLength - 1; ++i) {
            cells[count++] = body;
        }
    } else {
        cells[count++] = body;
        cells[count++] = loop;
        if (pose == Pulling) {
            cells[count++] = body;
        }
    }
    cells[count++] = head;
    if (!forward_) {
        std::reverse(cells, cells + count);
    }

    std::string mark;
    if (mode_ == Mode::Resting && restKind_ != 0) {
        mark = restKind_ == 1 ? "?" : "z";
    }
    const int start = left_ + shift;
    // confine() keeps room for the mark ahead of the head.
    std::string row(static_cast<std::size_t>(std::max(0, start - (!forward_ && !mark.empty() ? 1 : 0))), ' ');
    if (!forward_) {
        row += mark;
    }
    for (int i = 0; i < count; ++i) {
        row += cells[i];
    }
    if (forward_) {
        row += mark;
    }
    return row;
}

} // namespace mcpracktui

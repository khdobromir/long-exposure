#pragma once

#include <algorithm>
#include <array>
#include <numeric>

struct Pacing {
    bool benchmark{};

    [[nodiscard]] bool vsync() const { return preference_ && !benchmark; }
    [[nodiscard]] int limit() const { return !focused_ ? 10 : benchmark ? 0 : 60; }

    void update(double now, bool focused, bool toggle_benchmark, bool toggle_vsync) {
        focused_ = focused;
        if (!focused || now >= deadline_) benchmark = false;
        if (!focused) return;
        if (toggle_benchmark) {
            benchmark = !benchmark;
            deadline_ = now + 10;
        }
        if (toggle_vsync && !benchmark) preference_ = !preference_;
    }

private:
    bool preference_{true}, focused_{true};
    double deadline_{};
};

class FrameHistory {
public:
    void add(float ms) {
        samples_[next_] = ms;
        next_ = (next_ + 1) % samples_.size();
        count_ = std::min(count_ + 1, samples_.size());
    }
    [[nodiscard]] float average() const {
        return count_ ? std::accumulate(samples_.begin(), samples_.end(), 0.0f) / static_cast<float>(count_)
                      : 0;
    }
    [[nodiscard]] float p95() const {
        if (!count_) return 0;
        auto sorted = samples_;
        const auto rank = (count_ * 95 - 1) / 100;
        std::nth_element(sorted.data(), sorted.data() + rank, sorted.data() + count_);
        return sorted[rank];
    }

private:
    std::array<float, 120> samples_{};
    std::size_t next_{}, count_{};
};

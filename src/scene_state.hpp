#pragma once

#include <algorithm>
#include <cmath>

struct SceneState {
    double water_seconds{};
    float angle{}; // degrees around Y

    void update(float seconds, bool focused) {
        if (!focused) return;
        // Bound jumps after a stalled frame without accumulating catch-up work.
        water_seconds = std::fmod(water_seconds + std::min(seconds, 0.1f), 128.0);
        angle = std::fmod(angle + 20.0f * std::min(seconds, 0.1f), 360.0f);
    }
};

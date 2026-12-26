#pragma once

#include <algorithm>
#include <cmath>

struct SceneState {
    float angle{}; // degrees around Y

    void update(float seconds, bool focused) {
        if (!focused) return;
        // Bound jumps after a stalled frame without accumulating catch-up work.
        angle = std::fmod(angle + 20.0f * std::min(seconds, 0.1f), 360.0f);
    }
};

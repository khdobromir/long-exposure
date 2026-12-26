#include "scene_state.hpp"

#include <cmath>
#include <cstdio>

int main() {
    SceneState slow;
    SceneState fast;
    for (int i = 0; i < 30; ++i) slow.update(1.0f / 30, true);
    for (int i = 0; i < 120; ++i) fast.update(1.0f / 120, true);
    if (slow.angle <= 0 || std::abs(slow.angle - fast.angle) > 0.001f) {
        std::puts("Equal elapsed time must produce equal rotation at 30 and 120 Hz");
        return 1;
    }

    const float previous = slow.angle;
    slow.update(0.05f, false);
    if (slow.angle != previous) {
        std::puts("The scene moved while unfocused");
        return 1;
    }

    slow.update(5.0f, true);
    fast.update(0.1f, true);
    if (std::abs(slow.angle - fast.angle) > 0.001f) {
        std::puts("A long stall must advance the scene by at most 100 ms");
        return 1;
    }
}

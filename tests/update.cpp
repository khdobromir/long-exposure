#include "scene_state.hpp"
#include "diagnostics.hpp"

#include <cmath>
#include <cstdio>

int main() {
    Pacing timing;
    timing.update(1, true, false, true);
    timing.update(2, true, true, false);
    if (!timing.benchmark || timing.limit() != 0 || timing.vsync()) {
        std::puts("Benchmark must remove both limits");
        return 1;
    }
    timing.update(13, true, false, false);
    if (timing.benchmark || timing.limit() != 60 || timing.vsync()) {
        std::puts("Timeout must restore the previous VSync preference");
        return 1;
    }
    timing.update(14, true, false, true);
    timing.update(15, true, true, false);
    timing.update(16, false, false, false);
    if (timing.benchmark || timing.limit() != 10 || !timing.vsync()) {
        std::puts("Focus loss must cancel benchmark and save power");
        return 1;
    }
    FrameHistory frames;
    frames.add(500);
    for (int i = 1; i <= 120; ++i)
        frames.add(static_cast<float>(i));
    if (frames.p95() != 114 || frames.average() != 60.5f) {
        std::puts("Rolling frame times must discard the expired stall");
        return 1;
    }

    SceneState slow;
    SceneState fast;
    for (int i = 0; i < 30; ++i)
        slow.update(1.0f / 30, true);
    for (int i = 0; i < 120; ++i)
        fast.update(1.0f / 120, true);
    if (slow.angle <= 0 || std::abs(slow.angle - fast.angle) > 0.001f) {
        std::puts("Equal elapsed time must produce equal rotation at 30 and 120 Hz");
        return 1;
    }

    SceneState cycle;
    cycle.water_seconds = 127.95;
    cycle.update(.1f, true);
    if (std::abs(cycle.water_seconds - .05) > 1e-6 ||
        std::abs(slow.water_seconds - fast.water_seconds) > 1e-6 || slow.water_seconds < .99)
        return 1;
    const auto paused = slow.water_seconds;
    const float previous = slow.angle;
    slow.update(0.05f, false);
    if (slow.angle != previous || paused != slow.water_seconds) {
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

#include "photo_exposure.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}
}

int main() {
    using namespace photography;
    Exposure clock;
    clock.reset(1. / 1000.);
    require(clock.sample(1.f / 60.f) > 0.f && clock.complete() && clock.samples == 1,
            "Short shutter records exactly one actual frame");
    require(clock.sample(.1f) == 0.f, "Complete exposure must not accept another frame");
    for (double duration : shutter_values) {
        for (int fps : {24, 30, 60, 120, 144, 240}) {
            clock.reset(duration);
            double sum = 0.;
            unsigned steps = 0;
            while (!clock.complete() && steps < 4000) {
                sum += clock.sample(1.f / static_cast<float>(fps));
                ++steps;
                require(clock.progress() > 0.f && clock.progress() <= 1.f, "Progress bound");
            }
            require(clock.complete() && std::abs(sum - duration) < 1e-5 && clock.samples == steps,
                    "Frame durations integrate exactly to shutter across distinct FPS");
        }
    }
    clock.reset(2.);
    require(clock.sample(-1.f) == 0.f && clock.sample(0.f) == 0.f &&
            clock.sample(std::numeric_limits<float>::quiet_NaN()) == 0.f && clock.samples == 0,
            "Paused and invalid frame durations cannot accumulate light");
    require(std::abs(clock.sample(600.f) - .1f) < 1e-6f, "Stalled frame bound matches world clocks");
    require(sensitivity(400) == 2.f && sensitivity(100) == .5f, "ISO uses documented relative sensitivity");
    clock.reset(std::numeric_limits<double>::quiet_NaN());
    require(std::isfinite(clock.shutter), "Invalid requested exposure uses safe default");
    std::puts("Exposure clock invariants passed");
}

#include "weather_particles.hpp"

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
    using namespace weather;
    require(coverage(0.f, 0.f) == 0.f, "Dry air must contain no visible drops");
    require(coverage(1.f, .2f) == 1.f, "Full precipitation must expose low ranks");
    require(coverage(.25f, .82f) == 0.f, "A high rank should stay hidden in drizzle");
    require(coverage(.24f, .24f) > coverage(.23f, .24f), "Weather edges must feather in smoothly");
    for (bool snow : {false, true}) {
        for (int i = -4; i <= 4; ++i) {
            for (unsigned k = 0; k < slots_per_cell; ++k) {
                constexpr double t = 75.0;
                const auto a = particle(i, i + 2, -i, k, t, {1.0f, -.7f}, snow, 42);
                const auto b = particle(i, i + 2, -i, k, t, {1.0f, -.7f}, snow, 42);
                require(a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z,
                        "Same world cell must have identical position independent of observer");
                require(a.position.y >= static_cast<float>(i + 2) * layer_size &&
                        a.position.y <= static_cast<float>(i + 3) * layer_size, "Vertical cell range");
                require(a.rank >= 0.f && a.rank < 1.f && a.life >= 0.f && a.life <= 1.f, "Finite unit weights");
                const auto later = particle(i, i + 2, -i, k, t + .001, {1.0f, -.7f}, snow, 42);
                if (a.life > .9f) {
                    const float slope = (later.position.y - a.position.y) / .001f;
                    require(std::abs(slope - a.velocity.y) < .02f, "Continuous world fall before wrap");
                }
                const auto invalid = particle(i, i + 2, -i, k, std::numeric_limits<double>::infinity(),
                                              {std::numeric_limits<float>::quiet_NaN(), 0.f}, snow);
                require(std::isfinite(invalid.position.x) && std::isfinite(invalid.position.y) &&
                        std::isfinite(invalid.position.z), "Malformed external weather inputs stay finite");
                // No integration history: reaching the same elapsed time via
                // different render cadences cannot change world coordinates.
                double seconds30 = 0., seconds144 = 0.;
                for (int step=0; step<30; ++step) seconds30 += 1. / 30.;
                for (int step=0; step<144; ++step) seconds144 += 1. / 144.;
                const auto p30 = particle(i, i + 2, -i, k, seconds30, {.6f,.2f}, snow, 42);
                const auto p144 = particle(i, i + 2, -i, k, seconds144, {.6f,.2f}, snow, 42);
                require(std::abs(p30.position.x - p144.position.x) < 1e-4f &&
                        std::abs(p30.position.y - p144.position.y) < 1e-4f &&
                        std::abs(p30.position.z - p144.position.z) < 1e-4f,
                        "Particle position independent of frame rate");
                const auto remote = particle(i, i + 2, -i, k, 1.e8, {-500.f, 500.f}, snow, 1);
                require(std::isfinite(remote.position.x) && std::isfinite(remote.position.y) &&
                        std::isfinite(remote.position.z), "Bound drifting positions after very long time");
            }
        }
        const auto west = particle(-1, 0, 0, 0, 0., {}, snow);
        const auto east = particle(0, 0, 0, 0, 0., {}, snow);
        require(west.position.x < 0.f && east.position.x > 0.f, "Signed coordinate identity across origin");
    }
    std::puts("Weather particle invariants passed");
}

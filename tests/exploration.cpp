#include "district.hpp"

#include <raymath.h>

#include <cmath>
#include <cstdio>

namespace {
int failures{};
void check(bool pass, const char* message) {
    if (!pass) {
        std::puts(message);
        ++failures;
    }
}

bool near(float a, float b) {
    return std::abs(a - b) < 0.002f;
}

void run(Observer& observer, Input input, int frames = 60, int hz = 60,
         std::span<const BoundingBox> obstacles = {}) {
    for (int i = 0; i < frames; ++i)
        observer.update(input, 1.0f / static_cast<float>(hz), true, obstacles);
}

void routes() {
    const auto city = district::build();
    Observer a;
    // Descend to the tram reservation, then climb back along the rear alley.
    for (int i = 0; i < 290; ++i) {
        run(a, {.forward = true, .fast = true}, 1, 10, city.solids);
        const auto p = a.view().position;
        check(near(p.y, district::height(p.z) + 1.65f), "Eye left the terrain");
    }
    check(a.view().position.z < -41 && near(a.view().position.y, 1.65f), "Blocked route to tram street");
    run(a, {}, 2, 10, city.solids);
    run(a, {.right = true, .fast = true}, 37, 10, city.solids);
    run(a, {}, 2, 10, city.solids);
    run(a, {.back = true, .fast = true}, 313, 10, city.solids);
    check(a.view().position.z > 82 && near(a.view().position.y, 19.65f), "Rear lane does not reach crest");
    run(a, {}, 2, 10, city.solids);
    run(a, {.left = true, .fast = true}, 37, 10, city.solids);
    run(a, {}, 2, 10, city.solids);
    check(std::abs(a.view().position.x) < 0.1f, "Blocked cross street at crest");
    Observer b;
    run(b, {.left = true, .fast = true}, 30, 10, city.solids);
    check(b.view().position.x > -5 && b.view().position.x < -2,
          "Spawn frontage is missing collision or too close");
}

void walking() {
    Observer slow, fast, diagonal, precision, opposite;
    const auto start = slow.view().position;
    run(slow, {.forward = true}, 30, 30);
    run(fast, {.forward = true}, 120, 120);
    run(diagonal, {.forward = true, .right = true});
    run(precision, {.right = true, .precise = true});
    run(opposite, {.forward = true, .back = true, .left = true, .right = true});
    const float distance = start.z - slow.view().position.z;
    const auto offset = diagonal.view().position - start;
    check(distance > 1.45f && distance < 1.6f && near(slow.view().position.z, fast.view().position.z),
          "Walking must ease in and cover equal distances at 30 and 120 Hz");
    check(offset.x > 0 && near(std::hypot(offset.x, offset.z), distance), "Diagonal speed boost");
    check(precision.view().position.x > 0.4f && precision.view().position.x < 0.46f,
          "Precision walking speed");
    check(opposite.view().position == start, "Opposing keys did not cancel");
    const auto before = precision.view().position.x;
    run(precision, {}, 10);
    check(precision.speed() == 0 && precision.view().position.x - before < 0.02f, "Slippery stop");
    const auto paused = slow.view().position;
    slow.update({.forward = true, .mouse = {100, 100}}, 1, false, {});
    run(slow, {});
    check(slow.view().position == paused && slow.view().yaw == 0,
          "Focus loss must cancel input and momentum");
}

void camera() {
    Observer a, b;
    a.update({.mouse = {300, -2000}, .wheel = 100}, 0.03f, true, {});
    b.update({.mouse = {300, 70}}, 0.01f, true, {});
    check(a.view().pitch > 85 && a.view().pitch < 90 && near(a.view().yaw, b.view().yaw),
          "Pitch or mouse timing");
    check(a.view().direction().y > 0.99f && a.view().fov == 20, "Upward view or minimum FOV");
    run(a, {.forward = true});
    run(b, {.forward = true});
    check(a.view().position.x > 0 && Vector3Distance(a.view().position, b.view().position) < 0.002f,
          "Horizontal movement ignored yaw or depended on pitch");
    a.update({.mouse = {0, 4000}, .wheel = -100}, 0.01f, true, {});
    check(a.view().pitch < -85 && a.view().pitch > -90 && a.view().fov == 85, "Downward view or maximum FOV");
    a.update({.reset_fov = true}, 0.01f, true, {});
    check(a.view().fov == 60, "FOV reset");
}

void collision() {
    constexpr BoundingBox wall{{-5, 0, 72.99f}, {5, 30, 73}};
    constexpr BoundingBox side{{2, 0, 70}, {2.1f, 30, 76}};
    const std::array corner{wall, side};
    Observer a;
    a.update({.forward = true, .fast = true}, 8, true, corner);
    check(a.view().position.z >= 73.59f, "A stall must discard time beyond 100 ms");
    run(a, {.forward = true, .fast = true}, 5, 10, corner);
    check(near(a.view().position.z, 73.3f), "Tunneled through a thin wall or stopped short");
    run(a, {.forward = true, .right = true, .fast = true}, 10, 10, corner);
    check(near(a.view().position.x, 1.7f) && near(a.view().position.z, 73.3f), "Wall slide into corner");
    run(a, {.back = true}, 30, 60, corner);
    check(a.view().position.z > 73.9f, "Stuck in corner");
}

void flight() {
    Observer a;
    run(a, {.right = true});
    a.update({.mouse = {50, 80}, .wheel = 3}, 0.01f, true, {});
    const auto saved = a.view();
    a.update({.toggle = true}, 0.016f, true, {});
    check(a.aerial() && Vector3Distance(a.view().position, saved.position) < 0.1f, "Abrupt detachment");
    run(a, {.up = true, .fast = true}, 100, 10);
    check(near(a.view().position.y - district::height(saved.position.z), 120), "Altitude ceiling");
    run(a, {.right = true, .fast = true}, 100, 10);
    check(a.view().position.x <= 90 && a.view().position.x > 89, "Horizontal bounds");
    a.update({.toggle = true}, 0.02f, true, {});
    bool covered = false;
    for (int i = 0; i < 30; ++i) {
        run(a, {}, 1);
        covered |= a.fade() == 1;
    }
    check(covered && !a.aerial() && a.fade() == 0 && a.view().position == saved.position &&
              a.view().yaw == saved.yaw && a.view().pitch == saved.pitch && a.view().fov == saved.fov,
          "Return must conceal relocation and restore the observer");
    a.update({.toggle = true}, 0.02f, true, {});
    a.update({.reset = true}, 0.02f, true, {});
    check(!a.aerial() && a.view().position == View{}.position && a.view().yaw == 0 && a.speed() == 0,
          "Reset");
}

void rooftops() {
    const std::array roof{BoundingBox{{-4, 0, 66}, {4, 26, 70}}};
    Observer a;
    a.update({.toggle = true}, 0.02f, true, roof);
    run(a, {.forward = true, .fast = true}, 10, 10, roof);
    check(a.view().position.z > 70, "Flew into building");
    run(a, {.up = true, .fast = true}, 10, 10, roof);
    run(a, {.forward = true}, 4, 10, roof);
    run(a, {.down = true, .fast = true}, 15, 10, roof);
    check(a.view().position.z < 70 && a.view().position.y > 26 && a.view().position.y < 27, "Missed roof");
    run(a, {.forward = true, .down = true, .fast = true}, 20, 10, roof);
    const auto p = a.view().position;
    check(p.z < 66 && p.y > district::height(p.z) && p.y < district::height(p.z) + 1,
          "Aerial terrain clearance");
}
} // namespace

int main() {
    routes();
    walking();
    camera();
    collision();
    flight();
    rooftops();
    return failures != 0;
}

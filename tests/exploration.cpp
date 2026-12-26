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
    for (int hz : {30, 60, 120, 240}) {
        Observer walk, fast, diagonal, precise;
        run(walk, {.right = true}, hz, hz);
        run(fast, {.right = true, .fast = true}, hz, hz);
        run(diagonal, {.forward = true, .right = true}, hz, hz);
        run(precise, {.right = true, .fast = true, .precise = true}, hz, hz);
        // From rest the first 50 ms of walking cover 5 cm, the first 100 ms fast cover 20 cm.
        check(near(walk.speed(), 2) && near(walk.view().position.x, 1.95f), "Walking ramp or pace");
        check(near(fast.speed(), 4) && near(fast.view().position.x, 3.8f), "Fast ramp or pace");
        const auto offset = diagonal.view().position - View{}.position;
        check(offset.x > 0 && near(std::hypot(offset.x, offset.z), 1.95f), "Diagonal acceleration");
        check(near(precise.view().position.x, 0.45f), "Precision must start at full speed");

        auto slower = fast, reverse = fast, fine = fast;
        run(slower, {.right = true}, hz / 10, hz);
        check(near(slower.view().position.x, 4.02f) && near(slower.speed(), 2), "Fast to walk braking");
        run(reverse, {.left = true, .fast = true}, hz / 5, hz);
        // 8 cm forward while braking, then 20 cm accelerating and 24 cm cruising back.
        check(near(reverse.view().position.x, 3.44f) && near(reverse.speed(), 4), "Fast reversal");
        run(fine, {.left = true, .precise = true}, 1, hz);
        check(near(fine.speed(), 0.45f) && fine.view().position.x < fast.view().position.x,
              "Fast velocity carried into precision");
        const auto last = precise.view().position;
        run(precise, {.precise = true}, 1, hz);
        check(precise.view().position == last && precise.speed() == 0, "Precision drift");
        const auto fine_stop = fine.view().position;
        run(fine, {}, 1, hz);
        check(fine.view().position == fine_stop, "Releasing Ctrl and direction together drifted");

        run(walk, {}, hz / 10, hz);
        run(fast, {}, hz / 10, hz);
        check(near(walk.view().position.x, 1.97f) && walk.speed() == 0, "Walking stop");
        check(near(fast.view().position.x, 3.88f) && fast.speed() == 0, "Fast stop");
    }

    Observer a;
    run(a, {.forward = true, .back = true, .left = true, .right = true});
    check(a.view().position == View{}.position, "Opposing keys did not cancel");
    a.update({.right = true}, 0.025f, true, {});
    check(near(a.speed(), 0.5f), "Expected mean speed during initial acceleration");
    run(a, {.right = true});
    auto braking = a;
    braking.update({.left = true, .right = true}, 0.01f, true, {});
    check(near(braking.speed(), 1.5f), "Opposing keys should brake");
    braking.update({}, 0.01f, true, {});
    check(near(braking.speed(), 0.5f), "Second half of braking");
    braking.update({}, 0.01f, true, {});
    check(braking.speed() == 0, "Walking must stop in 20 ms");
    const auto paused = a.view().position;
    a.update({.forward = true, .mouse = {100, 100}}, 1, false, {});
    run(a, {});
    check(a.view().position == paused && a.view().yaw == 0, "Focus loss must cancel input and momentum");
}

void approach_wall() {
    const std::array wall{BoundingBox{{0.79f, 0, 72}, {0.8f, 30, 76}}};
    Observer a;
    run(a, {.right = true, .fast = true}, 9, 60, wall);
    auto reverse = a;
    const std::array closer{BoundingBox{{0.75f, 0, 72}, {0.8f, 30, 76}}};
    run(reverse, {.left = true, .fast = true}, 1, 10, closer);
    check(near(reverse.view().position.x, 0.378f), "Reversal must leave the wall within a long frame");
    run(a, {}, 6, 60, wall);
    check(near(a.view().position.x, 0.48f) && a.speed() == 0, "Braking should finish before the wall");
    run(a, {.right = true}, 2, 60, wall);
    run(a, {}, 2, 60, wall);
    check(near(a.view().position.x, 0.49f) && a.speed() == 0, "Stop at the wall");
}

void flight_pace() {
    for (int hz : {30, 60, 120, 240}) {
        Observer a;
        run(a, {.toggle = true}, 1, hz);
        run(a, {.right = true}, hz, hz);
        check(near(a.view().position.x, 5.81053f) && near(a.speed(), 6), "Aerial acceleration or speed");
        run(a, {.right = true, .fast = true}, hz, hz);
        check(near(a.speed(), 16), "Fast flight");
        run(a, {.right = true, .precise = true}, 1, hz);
        check(a.speed() > 14, "Ground precision response leaked into flight");
        run(a, {.right = true, .precise = true}, hz, hz);
        check(near(a.speed(), 0.45f), "Precision flight");
    }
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

void slope_clearance() {
    // At spawn the head is at 18.6167 m. Climbing 0.105 m reaches the canopy.
    constexpr BoundingBox canopy{{-1, 18.64f, 73}, {1, 20, 75}};
    constexpr BoundingBox wall{{-1, 0, 74.35f}, {1, 30, 75}};
    Observer a, b, c;
    run(a, {.back = true, .fast = true}, 1, 10, std::array{canopy, wall});
    run(b, {.back = true, .fast = true}, 1, 10, std::array{wall, canopy});
    check(near(a.view().position.z, 74.05f) && a.view().position == b.view().position,
          "Slope contact depends on obstacle order");
    run(c, {.back = true, .fast = true}, 1, 10, std::array{canopy});
    check(near(c.view().position.z, 74.105f) && c.view().position.y + tuning::radius <= canopy.min.y,
          "Uphill motion should stop at the underside of an overhang");
    // The substep ends beyond the lip, but head contact happens before leaving it.
    constexpr BoundingBox lip{{-1, 18.64f, 73}, {1, 20, 73.85f}};
    Observer d;
    run(d, {.back = true, .fast = true}, 1, 10, std::array{lip});
    check(near(d.view().position.z, 74.105f), "Skipped the lip of an overhang");
    constexpr BoundingBox ledge{{-1, 16, 73}, {1, 16.65f, 75}};
    Observer downhill;
    run(downhill, {.forward = true, .fast = true}, 1, 10, std::array{ledge});
    check(near(downhill.view().position.z, 73.925f), "Downhill foot contact");
    run(c, {.forward = true}, 1, 10, std::array{canopy});
    check(c.view().position.z < 74, "Cannot back out from under an overhang");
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
    approach_wall();
    flight_pace();
    camera();
    collision();
    slope_clearance();
    flight();
    rooftops();
    return failures != 0;
}

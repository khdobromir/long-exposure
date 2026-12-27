#include "exploration.hpp"
#include "terrain.hpp"
#include "parcels.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>

float district::height(float z) {
    for (std::size_t i = 1; i < profile.size(); ++i) {
        const auto [start, low] = profile[i - 1];
        const auto [end, high] = profile[i];
        if (z <= end) return std::lerp(low, high, (z - start) / (end - start));
    }
    return profile.back().height;
}

namespace {
Vector3 heading(float yaw) {
    return {std::sin(yaw * DEG2RAD), 0, -std::cos(yaw * DEG2RAD)};
}

// Integrate a linear velocity ramp, including the fraction at constant speed.
Vector3 travel(Vector3& velocity, Vector3 target, float acceleration, float dt) {
    const float ramp = Vector3Distance(velocity, target) / acceleration;
    const auto previous = velocity;
    velocity = Vector3MoveTowards(previous, target, acceleration * dt);
    return (previous + velocity) * (0.5f * std::min(dt, ramp)) + velocity * std::max(dt - ramp, 0.0f);
}

float eye_height(float z, float y, bool flying) {
    const float floor = district::height(z);
    return flying ? std::clamp(y, floor + tuning::radius, floor + tuning::ceiling) : floor + tuning::eye;
}

// The grade is monotone. Check only the part of the step inside the expanded
// footprint, including a possible head or foot contact before leaving it.
void clip_slope(Vector3 p, Vector3& next, bool flying, Vector3 low, Vector3 high) {
    if (std::max(p.z, next.z) <= low.z || std::min(p.z, next.z) >= high.z) return;
    float entry = std::clamp(p.z, low.z, high.z);
    float exit = std::clamp(next.z, low.z, high.z);
    const auto overlaps = [&](float z) {
        const float y = eye_height(z, p.y, flying);
        return y > low.y && y < high.y;
    };
    if (!overlaps(entry)) {
        if (!overlaps(exit)) return;
        // Only a terrain-induced vertical contact needs refinement.
        for (int i = 0; i < 20; ++i) {
            const float middle = (entry + exit) * 0.5f;
            if (middle == entry || middle == exit) break;
            if (overlaps(middle))
                exit = middle;
            else
                entry = middle;
        }
    }
    next.z = entry;
    next.y = eye_height(entry, p.y, flying);
}

// Project the walking disc out of both sides of high edges, including ends at gates.
void slide(Vector3& p, Vector3 delta, const parcels::Plan& plan) {
    auto pos = Vector2{p.x, p.z};
    const int steps = std::max(1, static_cast<int>(std::ceil(Vector3Length(delta) / .14f)));
    const auto step = Vector2{delta.x, delta.z} / static_cast<float>(steps);
    for (int k = 0; k < steps; ++k) {
        auto next = pos + step;
        for (int pass = 0; pass < 4; ++pass) {
            bool changed = false;
            for (auto id : plan.near(next)) {
                const auto& site = plan.sites[id];
                for (auto i = site.first_wall; i < site.first_wall + site.wall_count; i++) {
                    const auto& wall = plan.walls[i];
                    const auto d = wall.b - wall.a;
                    const float length2 = Vector2LengthSqr(d);
                    if (length2 < 1e-10f) continue;
                    const auto t = std::clamp(Vector2DotProduct(next - wall.a, d) / length2, 0.f, 1.f);
                    const auto v = next - (wall.a + d * t);
                    const float distance = Vector2Length(v);
                    if (distance >= tuning::radius - .00001f) continue;
                    const float drop =
                        std::lerp(wall.inside_a - wall.outside_a, wall.inside_b - wall.outside_b, t);
                    if (std::abs(drop) <= .16f) continue;
                    const auto normal =
                        distance > 1e-5f ? v / distance : Vector2Normalize(Vector2{-d.y, d.x});
                    next += normal * (tuning::radius - distance);
                    changed = true;
                }
            }
            if (!changed) break;
        }
        pos = next;
    }
    p.x = pos.x;
    p.z = pos.y;
}

void settle(Vector3& p, bool flying, const terrain::Field& field) {
    const auto grid = field.grid();
    const float x = std::max(0.f, grid.half_x() - tuning::radius);
    const float z = std::max(0.f, grid.half_z() - tuning::radius);
    p.x = std::clamp(p.x, -x, x);
    p.z = std::clamp(p.z, -z, z);
    const float floor = field.ground(p.x, p.z);
    p.y = flying ? std::clamp(p.y, floor + tuning::radius, floor + tuning::ceiling) : floor + tuning::eye;
}

void move(Vector3& p, Vector3 delta, bool flying, std::span<const BoundingBox> boxes) {
    using namespace tuning;
    constexpr float edge = district::limit - radius;
    // Expand each solid by the observer footprint. A substep shorter than the
    // radius cannot cross even a zero-thickness wall between overlap tests.
    const int steps = static_cast<int>(std::ceil(Vector3Length(delta) / radius));
    if (!steps) return;
    const Vector3 step = delta / static_cast<float>(steps);
    const float below = flying ? radius : eye;
    for (int i = 0; i < steps; ++i) {
        // Resolve axes independently to retain the tangent along a wall.
        for (auto axis : {&Vector3::x, &Vector3::z, &Vector3::y}) {
            if (step.*axis == 0) continue;
            Vector3 next = p;
            next.*axis += step.*axis;
            next.x = std::clamp(next.x, -edge, edge);
            next.z = std::clamp(next.z, -edge, edge);
            next.y = eye_height(next.z, next.y, flying);
            for (const auto& box : boxes) {
                if (next.x <= box.min.x - radius || next.x >= box.max.x + radius) continue;
                const Vector3 low = box.min - Vector3{radius, radius, radius};
                const Vector3 high = box.max + Vector3{radius, below, radius};
                if (axis == &Vector3::z && next.y != p.y) {
                    clip_slope(p, next, flying, low, high);
                    continue;
                }
                if (next.z <= low.z || next.z >= high.z || next.y <= low.y || next.y >= high.y) continue;
                if (p.*axis <= low.*axis)
                    next.*axis = low.*axis;
                else if (p.*axis >= high.*axis)
                    next.*axis = high.*axis;
            }
            p = next;
        }
    }
}
} // namespace

Vector3 View::direction() const {
    auto forward = heading(yaw) * std::cos(pitch * DEG2RAD);
    forward.y = std::sin(pitch * DEG2RAD);
    return forward;
}

Observer::Observer(const terrain::Field& field) : Observer(field, {{-56, 0, 98}, 42, -13}) {}

Observer::Observer(const terrain::Field& field, View start) : view_(start) {
    resettle(field);
}

void Observer::resettle(const terrain::Field& field) {
    if (auto plan = field.development()) slide(aerial_ ? ground_.position : view_.position, {}, *plan);
    settle(view_.position, aerial_, field);
    if (aerial_) settle(ground_.position, false, field);
}

void Observer::update(Input input, float seconds, bool active, std::span<const BoundingBox> obstacles,
                      const terrain::Field* field) {
    using namespace tuning;
    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    speed_ = 0;
    if (!active) {
        velocity_ = {};
        return;
    }
    if (input.reset) {
        *this = field ? Observer(*field) : Observer{};
        return;
    }
    if (input.toggle && !returning_) {
        velocity_ = {};
        if (!aerial_) {
            ground_ = view_;
            aerial_ = true;
            lift_ = 1;
        } else {
            // Never interpolate a path through buildings. Relocate only when fully covered.
            returning_ = true;
        }
    }
    if (returning_) {
        fade_ = std::clamp(fade_ + (aerial_ ? dt : -dt) / 0.14f, 0.0f, 1.0f);
        if (fade_ == 0) returning_ = false;
        if (fade_ == 1) {
            view_ = ground_;
            aerial_ = false;
            lift_ = 0;
        }
        return;
    }
    view_.yaw = std::remainder(view_.yaw + input.mouse.x * sensitivity, 360.0f);
    view_.pitch = std::clamp(view_.pitch - input.mouse.y * sensitivity, -89.0f, 89.0f);
    view_.fov = input.reset_fov ? fov : std::clamp(view_.fov - input.wheel, min_fov, max_fov);
    if (dt == 0) return;

    const auto forward = heading(view_.yaw);
    const Vector3 right{-forward.z, 0, forward.x};
    auto intent = forward * static_cast<float>(input.forward - input.back) +
                  right * static_cast<float>(input.right - input.left);
    if (aerial_) intent.y = static_cast<float>(input.up - input.down);
    const float pace = input.precise ? precision
                       : aerial_     ? (input.fast ? fly_fast : fly)
                                     : (input.fast ? fast : walk);
    const auto desired = Vector3Normalize(intent) * pace;
    const auto previous = view_.position;
    const auto advance = [&](Vector3 delta) {
        const auto start = view_.position;
        if (field) {
            if (!aerial_ && field->development())
                slide(view_.position, delta, *field->development());
            else
                view_.position += delta;
            settle(view_.position, aerial_, *field);
        } else
            move(view_.position, delta, aerial_, obstacles);
        const auto actual = view_.position - start;
        if (field && field->development() && !aerial_) {
            // Preserve velocity along oblique walls when both world axes are clipped.
            const Vector3 blocked{delta.x - actual.x, 0, delta.z - actual.z};
            const float length2 = Vector3LengthSqr(blocked);
            if (length2 > 1e-8f && actual.x * actual.x + actual.z * actual.z < 1e-8f) {
                view_.position = start;
                velocity_ = {};
                return;
            }
            if (length2 > 1e-8f)
                velocity_ -= blocked * (std::max(0.f, Vector3DotProduct(velocity_, blocked)) / length2);
            return;
        }
        for (auto axis : {&Vector3::x, &Vector3::y, &Vector3::z}) {
            if (std::abs(delta.*axis - actual.*axis) > 0.0001f) velocity_.*axis = 0;
        }
    };
    if (aerial_) {
        auto delta = travel(velocity_, desired, 95.0f, dt);
        if (lift_ > 0) {
            const float next = std::max(0.0f, lift_ - dt / 0.4f);
            const auto ease = [](float t) { return t * t * (3 - 2 * t); };
            if (intent.y == 0) delta.y += 1.5f * (ease(lift_) - ease(next));
            lift_ = intent.y == 0 ? next : 0;
        }
        advance(delta);
    } else if (input.precise) {
        velocity_ = {}; // No momentum even if Ctrl and the direction are released together.
        advance(desired * dt);
    } else {
        // Brake to the point of minimum speed along the velocity ramp (zero on reversal).
        // Resolve contact before accelerating away, even if both happen in one frame.
        const auto change = desired - velocity_;
        const float squared = Vector3LengthSqr(change);
        const float opposing = -Vector3DotProduct(velocity_, change);
        float remaining = dt;
        if (opposing > 0) {
            const auto slowest = opposing >= squared ? desired : velocity_ + change * (opposing / squared);
            const float duration = std::min(dt, Vector3Distance(velocity_, slowest) / braking);
            advance(travel(velocity_, slowest, braking, duration));
            remaining -= duration;
        }
        if (remaining > 0) advance(travel(velocity_, desired, acceleration, remaining));
    }
    auto actual = view_.position - previous;
    if (!aerial_) actual.y = 0;
    speed_ = Vector3Length(actual) / dt;
}

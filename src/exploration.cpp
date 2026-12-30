#include "exploration.hpp"
#include "terrain.hpp"
#include "waterfront.hpp"
#include "buildings.hpp"
#include "vegetation.hpp"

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

// Return the shortest outward displacement, including after a layer change.
Vector2 correction(buildings::Rect q, Vector2 p) {
    const Vector2 v = p - Vector2Clamp(p, {q.left, q.front}, {q.right, q.back});
    const float d = Vector2Length(v);
    if (d >= tuning::radius - .00002f) return {};
    if (d > 1e-6f) return v * ((tuning::radius - d) / d);
    const auto r = q.expand(tuning::radius);
    const Vector2 directions[]{{r.left - p.x, 0}, {r.right - p.x, 0}, {0, r.front - p.y}, {0, r.back - p.y}};
    return *std::ranges::min_element(directions, {}, Vector2LengthSqr);
}

bool repel(Vector2& p, const parcels::Site& site, buildings::Rect rect) {
    const auto v = correction(rect, site.local(p));
    if (v.x == 0 && v.y == 0) return false;
    p += site.tangent * v.x + site.inward * v.y;
    return true;
}

// Resolve an entire sloping guard as one solid so individual posts cannot catch a slide.
bool boundaries(const terrain::Field& field, Vector2& pos,
                float* altitude = nullptr, bool lift = false) {
    const auto& plan = *field.development();
    const auto& layout = *field.architecture();
    bool changed = false;
    if (plan.map.grid.contains(pos.x, pos.y)) {
        const auto bin = static_cast<roads::Id>(plan.bin(pos));
        if (const auto* grove = field.plants()) {
            for (auto id : grove->bins[bin]) {
                const auto& tree = grove->plants[id];
                const float distance = Vector2Distance(pos, tree.base);
                const float reach = tree.radius() + tuning::radius;
                if (distance >= reach - .00001f) continue;
                if (altitude) {
                    const float top = tree.ground + tree.trunk_height() + tuning::radius;
                    if (lift) *altitude = std::max(*altitude, top);
                    if (*altitude >= top - .00002f) continue;
                }
                const auto normal = distance > .00001f ? (pos - tree.base) / distance : Vector2{1, 0};
                pos += normal * (reach - distance);
                changed = true;
            }
        }
        const auto& network = layout.utilities;
        for (auto id : network.bins[static_cast<roads::Id>(plan.bin(pos))]) {
            const auto& support = network.supports[id];
            const float distance = Vector2Distance(pos, support.base);
            const float reach = support.radius + tuning::radius;
            if (distance >= reach - .00001f) continue;
            if (altitude) {
                const float top = support.ground + support.height + tuning::radius;
                if (lift) *altitude = std::max(*altitude, top);
                if (*altitude >= top - .00002f) continue;
            }
            const auto normal = distance > .00001f ? (pos - support.base) / distance : support.facing;
            pos += normal * (reach - distance);
            changed = true;
        }
    }
    for (auto id : layout.nearby_boundaries(plan, pos)) {
        const auto& w = layout.boundaries[id];
        const float length = Vector2Distance(w.a, w.b);
        const auto axis = (w.b - w.a) / length;
        const Vector2 normal{-axis.y, axis.x};
        const Vector2 p{Vector2DotProduct(pos - w.a, axis), Vector2DotProduct(pos - w.a, normal)};
        const auto v = correction({0, -w.half, length, w.half}, p);
        if (v.x == 0 && v.y == 0) continue;
        if (altitude) {
            const float t = std::clamp(p.x / length, 0.f, 1.f);
            const float top = std::lerp(w.low, w.high, t) + w.height + tuning::radius;
            if (lift) *altitude = std::max(*altitude, top);
            if (*altitude >= top - .00002f) continue;
        }
        pos += axis * v.x + normal * v.y;
        changed = true;
    }
    return changed;
}

// Project the walking disc out of both sides of high edges, including ends at gates.
void slide(Vector3& p, Vector3 delta, const terrain::Field& field) {
    const auto& plan = *field.development();
    const auto* layout = field.architecture();
    auto pos = Vector2{p.x, p.z};
    const int steps = std::max(1, static_cast<int>(std::ceil(Vector3Length(delta) / .14f)));
    const auto step = Vector2{delta.x, delta.z} / static_cast<float>(steps);
    for (int k = 0; k < steps; ++k) {
        auto next = pos + step;
        for (int pass = 0; pass < 4; ++pass) {
            bool changed = layout && boundaries(field, next);
            for (auto id : plan.near(next)) {
                const auto& site = plan.sites[id];
                if (layout && !layout->lots[id].view_gap) changed |= repel(next, site, layout->lots[id].base);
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

// Project onto the tangent instead of pushing straight inland, which
// would accelerate a lateral step on the steep returns of the basin.
void slide_quay(Vector3 start, Vector3& p) {
    const float limit = coast::walking_limit(p.x, tuning::radius);
    if (p.z >= limit) return;
    const auto step = p - start;
    const float here = coast::walking_limit(start.x, tuning::radius);
    const float slope = std::abs(step.x) > .0001f ? (limit - here) / step.x
                                                  : (coast::walking_limit(p.x + .01f, tuning::radius) -
                                                     coast::walking_limit(p.x - .01f, tuning::radius)) /
                                                        .02f;
    const float adjustment = (limit - p.z) / (1 + slope * slope);
    p.x -= adjustment * slope;
    p.z = std::max(p.z + adjustment, coast::walking_limit(p.x, tuning::radius));
    if (Vector3LengthSqr(p - start) > Vector3LengthSqr(step) + .0001f)
        p = {start.x, start.y, std::max(start.z + step.z, here)};
}

void settle(Vector3& p, bool flying, const terrain::Field& field) {
    const auto grid = field.grid();
    const float x = std::max(0.f, grid.half_x() - tuning::radius);
    const float z = std::max(0.f, grid.half_z() - tuning::radius);
    p.x = std::clamp(p.x, -x, x);
    float low = -z;
    if (field.coastal()) low = flying ? coast::flight_limit : coast::walking_limit(p.x, tuning::radius);
    p.z = std::clamp(p.z, low, z);
    float floor = field.ground(p.x, p.z);
    const float top = field.coastal() ? coast::ceiling : floor + tuning::ceiling;
    if (field.coastal() && flying && p.z < -200 && p.z >= coast::walking_limit(p.x, tuning::radius) - 1.5f)
        floor = coast::deck + .22f;
    p.y = flying ? std::clamp(p.y, floor + tuning::radius, top) : floor + tuning::eye;
}

// Resolve horizontal travel at the old altitude, then take the vertical step.
// The same vertical pass lifts a camera caught inside a replacement building.
void fly_district(Vector3& p, Vector3 delta, const terrain::Field& field) {
    const auto& plan = *field.development();
    const auto& buildings = field.architecture()->lots;
    const int steps = std::max(1, static_cast<int>(std::ceil(Vector3Length(delta) / .14f)));
    const Vector3 step = delta / static_cast<float>(steps);
    for (int k = 0; k < steps; k++) {
        auto next = Vector2{p.x + step.x, p.z + step.z};
        if (step.x != 0 || step.z != 0) {
            for (int pass = 0; pass < 4; pass++) {
                bool blocked = boundaries(field, next, &p.y);
                for (auto id : plan.near(next)) {
                    const auto& s = plan.sites[id];
                    buildings[id].solids([&](buildings::Rect q, float low, float high) {
                        if (p.y > s.level + low - tuning::radius + .00002f &&
                            p.y < s.level + high + tuning::radius - .00002f)
                            blocked |= repel(next, s, q);
                    });
                }
                if (!blocked) break;
            }
        }
        const float previous = p.y;
        p = {next.x, p.y + step.y, next.y};
        settle(p, true, field);
        boundaries(field, next, &p.y, true);
        for (auto id : plan.near(next)) {
            const auto& s = plan.sites[id];
            const auto local = s.local(next);
            buildings[id].solids([&](buildings::Rect q, float low, float high) {
                const float bottom = s.level + low - tuning::radius, top = s.level + high + tuning::radius;
                if (p.y <= bottom || p.y >= top || Vector2LengthSqr(correction(q, local)) == 0) return;
                p.y = previous <= bottom + .00002f && step.y > 0 ? bottom : top;
            });
        }
    }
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
    if (coastal_ && !field.coastal()) {
        const auto p = view_.position;
        if (p.z < -field.grid().half_z() + tuning::radius ||
            (aerial_ && (ground_.position.z < -field.grid().half_z() + tuning::radius ||
                         p.y > field.ground(p.x, p.z) + tuning::ceiling)))
            suspended_ = CoastalPose{view_, ground_, aerial_};
    }
    if (field.coastal() && suspended_) {
        view_ = suspended_->view;
        ground_ = suspended_->ground;
        aerial_ = suspended_->aerial;
        suspended_.reset();
        velocity_ = {};
        returning_ = false;
        lift_ = fade_ = 0;
    }
    coastal_ = field.coastal();
    if (field.development()) slide(aerial_ ? ground_.position : view_.position, {}, field);
    if (aerial_ && field.architecture()) fly_district(view_.position, {}, field);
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
                slide(view_.position, delta, *field);
            else if (aerial_ && field->architecture())
                fly_district(view_.position, delta, *field);
            else
                view_.position += delta;
            if (field->coastal() && !aerial_ && view_.position.z < -200) slide_quay(start, view_.position);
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

#include "routing.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <queue>

namespace roads {
const char* describe(Failure failure) {
    switch (failure) {
    case Failure::none:
        return "connected";
    case Failure::invalid:
        return "invalid endpoint or settings";
    case Failure::departure:
        return "no feasible departure";
    case Failure::arrival:
        return "no feasible arrival";
    case Failure::exhausted:
        return "reachable states exhausted";
    case Failure::budget:
        return "expansion budget exceeded";
    case Failure::geometry:
        return "no valid refinement";
    }
    return "unknown";
}

namespace {
float square(float x) {
    return x * x;
}

float grade_cost(float grade, Design d, const Parameters& p) {
    const float over = std::max(0.f, grade - d.preferred);
    return 1 + p.grade * square(grade / d.preferred) + p.excess * square(over / (d.limit - d.preferred));
}

bool angle_allowed(const Terminal& end, Vector2 out) {
    // At least 55 degrees between streets sharing an apron.
    for (auto arm : end.arms)
        if (Vector2DotProduct(out, arm) > 0.57358f) return false;
    return true;
}

bool inside(const terrain::Grid& grid, const Request& r, Vector2 point) {
    const float half = r.design.width / 2;
    return std::abs(point.x) <= grid.half_x() - (r.entrances ? 0 : half) &&
           std::abs(point.y) <= grid.half_z() - half;
}

// A conservative metre raster avoids scanning every existing street at every search step.
struct Clearance {
    int width{}, height{};
    std::vector<unsigned char> mask;

    Clearance(terrain::Grid grid, const Request& r, const Parameters& p) {
        if (r.occupied.empty()) return;
        width = 2 * static_cast<int>(std::ceil(grid.half_x())) + 1;
        height = 2 * static_cast<int>(std::ceil(grid.half_z())) + 1;
        mask.resize(static_cast<std::size_t>(width * height));
        for (auto [center, radius] : r.occupied) {
            const float size = radius + r.design.width / 2 + p.setback;
            const int extent = static_cast<int>(std::ceil(size));
            const int x = static_cast<int>(std::round(center.x)) + width / 2;
            const int y = static_cast<int>(std::round(center.y)) + height / 2;
            for (int j = std::max(0, y - extent); j <= std::min(height - 1, y + extent); ++j)
                for (int i = std::max(0, x - extent); i <= std::min(width - 1, x + extent); ++i) {
                    const Vector2 point{static_cast<float>(i - width / 2),
                                        static_cast<float>(j - height / 2)};
                    if (Vector2DistanceSqr(center, point) < size * size)
                        mask[static_cast<std::size_t>(j * width + i)] = 1;
                }
        }
    }

    bool occupied(Vector2 point) const {
        if (mask.empty()) return false;
        const int x = static_cast<int>(std::round(point.x)) + width / 2;
        const int y = static_cast<int>(std::round(point.y)) + height / 2;
        return mask[static_cast<std::size_t>(y * width + x)] != 0;
    }
};

float evaluate(const terrain::Field& field, const Request& r, const Parameters& p, const Clearance& space,
               Vector2 a, Vector2 b) {
    const auto grid = field.grid();
    if (!inside(grid, r, a) || !inside(grid, r, b)) return blocked;
    const auto d = r.design;
    const Vector2 delta = b - a;
    const float length = Vector2Length(delta);
    if (length < 0.001f) return blocked;
    const auto unit = delta / length;
    if ((a == r.from.point && !angle_allowed(r.from, unit)) ||
        (b == r.to.point && !angle_allowed(r.to, Vector2Negate(unit))))
        return blocked;
    const Vector2 side = Vector2{-unit.y, unit.x} * (d.width / 2);
    if (!grid.contains(a.x + side.x, a.y + side.y) || !grid.contains(a.x - side.x, a.y - side.y) ||
        !grid.contains(b.x + side.x, b.y + side.y) || !grid.contains(b.x - side.x, b.y - side.y))
        return blocked;
    for (auto [center, radius] : r.protected_areas) {
        const float u = std::clamp(Vector2DotProduct(center - a, unit), 0.f, length);
        if (Vector2DistanceSqr(a + unit * u, center) < square(radius + d.width / 2)) return blocked;
    }
    const int steps = static_cast<int>(std::ceil(length / 1.5f));
    const float run = length / static_cast<float>(steps);
    float sum = 0, last = 0;
    for (int i = 0; i <= steps; ++i) {
        const auto q = Vector2Lerp(a, b, static_cast<float>(i) / static_cast<float>(steps));
        if (space.occupied(q) && Vector2DistanceSqr(q, r.from.point) > square(r.from.apron) &&
            Vector2DistanceSqr(q, r.to.point) > square(r.to.apron))
            return blocked;
        const float h = field.sample(q.x, q.y).height;
        if (i) {
            const float grade = std::abs(h - last) / run;
            if (grade > d.limit) return blocked;
            sum += grade_cost(grade, d, p);
        }
        last = h;
        const float left = field.sample(q.x + side.x, q.y + side.y).height;
        const float right = field.sample(q.x - side.x, q.y - side.y).height;
        const float cut = std::max(std::abs(left - h), std::abs(right - h));
        const float cross = cut / (d.width * 0.5f);
        if (cross > p.max_cross || cut > p.max_cut) return blocked;
        const float margin =
            std::min(grid.half_x() - std::abs(q.x), grid.half_z() - std::abs(q.y)) - d.width / 2;
        const float border = r.entrances ? 0.f : std::max(0.f, 1 - margin / 12);
        sum += (i == 0 || i == steps ? 0.5f : 1.f) * (p.cross * square(cross) + p.boundary * square(border));
    }
    return sum * run;
}

constexpr int headings = 32;
struct Step {
    int x, z;
    Vector2 delta;
};

struct State {
    float cost{blocked}, traversal{-1};
    int previous{-1};
};

struct Entry {
    float estimate, cost;
    int id;
    bool operator<(const Entry& other) const {
        if (estimate != other.estimate) return estimate > other.estimate;
        return id > other.id;
    }
};

struct Frontier : std::priority_queue<Entry> {
    std::size_t bytes() const { return c.capacity() * sizeof(Entry); }
};
} // namespace

float turn_cost(Vector2 before, Vector2 after, Design d) {
    const float a = Vector2Length(before), b = Vector2Length(after);
    if (a == 0 || b == 0) return 0;
    const float cosine = std::clamp(Vector2DotProduct(before, after) / (a * b), -1.f, 1.f);
    // Each circular fillet may consume up to half of either adjacent step.
    if (square(d.radius) * (1 - cosine) > square(0.5f * std::min(a, b)) * (1 + cosine)) return blocked;
    return d.bend * 2 * (1 - cosine) / (0.5f * (a + b));
}

float segment_cost(const terrain::Field& field, const Request& r, Vector2 a, Vector2 b, const Parameters& p) {
    return evaluate(field, r, p, Clearance(field.grid(), r, p), a, b);
}

Route route(const terrain::Field& field, const Request& r, const Parameters& p, bool dijkstra) {
    Route result;
    const auto grid = field.grid();
    const auto d = r.design;
    const auto start = r.from.point, goal = r.to.point;
    if (!inside(grid, r, start) || !inside(grid, r, goal) || start == goal ||
        !(p.spacing >= 1 && p.spacing <= 100) ||
        !(d.width > 0 && d.preferred > 0 && d.limit > d.preferred && d.radius > 0 && d.bend >= 0) ||
        !(p.grade >= 0 && p.grade < 1 && p.excess > 0 && p.boundary >= 0 && p.cross >= 0) ||
        grid.half_x() > 2000 || grid.half_z() > 2000 ||
        (2 * grid.half_x() / p.spacing + 1) * (2 * grid.half_z() / p.spacing + 1) > 250000) {
        result.failure = Failure::invalid;
        return result;
    }
    std::array<Step, headings> steps{};
    int count = 0;
    for (int z = -3; z <= 3; ++z)
        for (int x = -3; x <= 3; ++x)
            if (std::gcd(x, z) == 1)
                steps[static_cast<std::size_t>(count++)] = {
                    x, z, Vector2{static_cast<float>(x), static_cast<float>(z)} * p.spacing};
    const int width = static_cast<int>(2 * grid.half_x() / p.spacing) + 1;
    const int height = static_cast<int>(2 * grid.half_z() / p.spacing) + 1;
    const int x0 = static_cast<int>((start.x + grid.half_x()) / p.spacing);
    const int z0 = static_cast<int>((start.y + grid.half_z()) / p.spacing);
    const auto position = [&](int x, int z) {
        return start + Vector2{static_cast<float>(x - x0), static_cast<float>(z - z0)} * p.spacing;
    };
    const auto offset = (goal - start) / p.spacing;
    const auto nearest =
        position(x0 + static_cast<int>(std::round(offset.x)), z0 + static_cast<int>(std::round(offset.y)));
    const bool snap = nearest.x != goal.x || nearest.y != goal.y;
    const Clearance space(grid, r, p);
    if (!snap && std::ranges::none_of(steps, [&](const Step& step) {
            return evaluate(field, r, p, space, goal - step.delta, goal) < blocked;
        })) {
        result.failure = Failure::arrival;
        return result;
    }
    // Jensen's inequality bounds the grade integral for any remaining length.
    // The cheapest length for a given rise uses the tangent from the origin.
    const float target = field.sample(goal.x, goal.y).height;
    const float b = p.excess / square(d.limit - d.preferred);
    const float optimum = std::sqrt((1 + b * square(d.preferred)) / (p.grade / square(d.preferred) + b));
    const auto heuristic = [&](Vector2 q) {
        if (dijkstra) return 0.f;
        const float rise = std::abs(field.sample(q.x, q.y).height - target);
        const float run = std::max(Vector2Distance(q, goal), rise / optimum);
        return run > 0 ? run * grade_cost(rise / run, d, p) : 0.f;
    };

    std::array<std::array<float, headings>, headings> turns{};
    for (std::size_t i = 0; i < steps.size(); ++i)
        for (std::size_t j = 0; j < steps.size(); ++j)
            turns[i][j] = turn_cost(steps[i].delta, steps[j].delta, d);

    std::vector<State> states(static_cast<std::size_t>(width * height * headings));
    Frontier queue;
    queue.push({0, 0, -1});
    float best = blocked;
    int last = -1;
    while (!queue.empty()) {
        result.frontier = std::max(result.frontier, queue.size());
        const auto current = queue.top();
        queue.pop();
        if (current.estimate >= best) break;
        const int id = current.id;
        if (id >= 0 && states[static_cast<std::size_t>(id)].cost < current.cost) continue;
        const int x = id < 0 ? x0 : id / headings % width;
        const int z = id < 0 ? z0 : id / headings / width;
        const auto here = position(x, z);
        const auto heading = static_cast<std::size_t>(id < 0 ? 0 : id % headings);
        if (!snap && here.x == goal.x && here.y == goal.y) {
            best = current.cost;
            last = id;
            break;
        }
        if (result.expanded >= p.budget) {
            result.failure = Failure::budget;
            break;
        }
        ++result.expanded;
        if (snap && (id < 0 || Vector2Distance(here, goal) >= p.spacing * 0.5f) &&
            Vector2Distance(here, goal) <= 3.61f * p.spacing) {
            const float bend = id < 0 ? 0 : turn_cost(steps[heading].delta, goal - here, d);
            const float cost = current.cost + bend + evaluate(field, r, p, space, here, goal);
            if (cost < best) {
                best = cost;
                last = id;
            }
        }
        for (std::size_t j = 0; j < steps.size(); ++j) {
            const float bend = id < 0 ? 0 : turns[heading][j];
            if (bend == blocked) continue;
            const int i = x + steps[j].x, k = z + steps[j].z;
            if (i < 0 || i >= width || k < 0 || k >= height) continue;
            const int next = (k * width + i) * headings + static_cast<int>(j);
            auto& state = states[static_cast<std::size_t>(next)];
            if (current.cost + bend >= state.cost) continue;
            const auto q = position(i, k);
            // The directed primitive uniquely determines its predecessor position.
            if (state.traversal < 0) state.traversal = evaluate(field, r, p, space, here, q);
            const float cost = current.cost + bend + state.traversal;
            if (cost >= state.cost) continue;
            state.cost = cost;
            state.previous = id;
            queue.push({cost + heuristic(q), cost, next});
        }
    }
    result.bytes = states.capacity() * sizeof(State) + queue.bytes() + space.mask.capacity() + sizeof(turns);
    if (result.failure != Failure::none) return result;
    if (best == blocked) {
        result.failure = result.expanded <= 1 ? Failure::departure : Failure::exhausted;
        return result;
    }
    result.cost = best;
    if (snap) result.points.push_back(goal);
    for (int id = last; id >= 0; id = states[static_cast<std::size_t>(id)].previous)
        result.points.push_back(position(id / headings % width, id / headings / width));
    result.points.push_back(start);
    std::ranges::reverse(result.points);
    return result;
}
} // namespace roads

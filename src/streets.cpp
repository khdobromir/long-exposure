#include "streets.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>

namespace streets {
namespace {
using namespace roads;
using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}

Vector2 left(Vector2 d) {
    return {-d.y, d.x};
}
Vector2 doubled(Vector2 d) {
    return {d.x * d.x - d.y * d.y, 2 * d.x * d.y};
}
Vector2 align(Vector2 d, Vector2 reference) {
    return Vector2DotProduct(d, reference) < 0 ? Vector2Negate(d) : d;
}

} // namespace

float variation(terrain::Seed seed, Vector2 p) {
    seed ^= static_cast<unsigned>(std::lround(8 * p.x)) * 0x9e3779b9u;
    seed ^= static_cast<unsigned>(std::lround(8 * p.y)) * 0x85ebca6bu;
    seed = (seed ^ (seed >> 16)) * 0x7feb352du;
    seed = (seed ^ (seed >> 15)) * 0x846ca68bu;
    return static_cast<float>(seed >> 8) / 16777216;
}

Guidance guidance(const terrain::Field& field, Vector2 p, Vector2 corridor, float distance) {
    const auto height = [&](float x, float z) { return field.sample(p.x + x, p.y + z).height; };
    const Vector2 g{(height(6, 0) - height(-6, 0)) / 12, (height(0, 6) - height(0, -6)) / 12};
    const float grade = Vector2Length(g), hill = smooth((grade - 0.035f) / 0.15f);
    const auto contour = grade > 1e-5f ? left(g / grade) : Vector2{1, 0};
    const auto plain =
        Vector2Lerp(Vector2{1, 0}, doubled(Vector2Normalize(corridor)), 0.42f * smooth(1 - distance / 65));
    auto axis = Vector2Lerp(plain, doubled(contour), hill);
    if (Vector2LengthSqr(axis) < 0.0001f) axis = doubled(contour);
    const float angle = 0.5f * std::atan2(axis.y, axis.x);
    const auto grid = field.grid();
    const float margin = std::min(grid.half_x() - std::abs(p.x), grid.half_z() - std::abs(p.y));
    const auto terrace = terrain::coast.terraces.front();
    const float suitability =
        smooth((margin - 4) / 16) * smooth((Vector2Distance(terrace.center, p) - terrace.radius - 5) / 18) *
        (1 - 0.58f * smooth((height(0, 0) - 10) / 40)) * (1 - smooth((grade - 0.16f) / 0.38f)) *
        (0.55f + 0.45f * smooth(1 - distance / 120));
    return {{std::cos(angle), std::sin(angle)}, suitability, hill};
}

namespace {
struct Port {
    Id edge{missing}, sample{};
    float along{};
};

Point site(const Graph& graph, Port p) {
    return graph.edges[p.edge].line[p.sample];
}
Id endpoint(const Graph& graph, Port p) {
    const auto& e = graph.edges[p.edge];
    return p.sample == 0 ? e.from : p.sample + 1 == e.line.size() ? e.to : missing;
}
bool usable(const Graph& graph, Port p, float gap) {
    const auto& e = graph.edges[p.edge];
    if (pedestrian(e.kind)) return false;
    Id node = endpoint(graph, p);
    if (node != missing) return graph.nodes[node].incident.size() == 1 && e.kind != Class::tram;
    return std::min(p.along, e.length - p.along) >= gap;
}
Vector2 tangent(const Graph& graph, Port p) {
    const auto& line = graph.edges[p.edge].line;
    return Vector2Normalize(line[std::min(p.sample + 1, line.size() - 1)].xz -
                            line[p.sample ? p.sample - 1 : 0].xz);
}
bool departure(const Graph& graph, Port p, Vector2 direction, float cosine) {
    if (auto node = endpoint(graph, p); node != missing) {
        for (auto id : graph.nodes[node].incident) {
            const auto& edge = graph.edges[id];
            auto q = edge.line[edge.from == node ? 1 : edge.line.size() - 2].xz;
            if (Vector2DotProduct(Vector2Normalize(q - graph.nodes[node].site.xz), direction) > cosine)
                return false;
        }
        return true;
    }
    const auto& line = graph.edges[p.edge].line;
    const auto origin = line[p.sample].xz;
    const auto ok = [&](Id i) {
        return Vector2DotProduct(Vector2Normalize(line[i].xz - origin), direction) <= cosine;
    };
    return (!p.sample || ok(p.sample - 1)) && (p.sample + 1 == line.size() || ok(p.sample + 1));
}

// Rebuild after a split. No iterator or sample number survives a mutation.
struct Index {
    const Graph& graph;
    terrain::Grid grid;
    static constexpr float cell = 12;
    int width = 1 + static_cast<int>(2 * grid.half_x() / cell);
    int depth = 1 + static_cast<int>(2 * grid.half_z() / cell);
    std::vector<std::vector<Port>> bins = std::vector<std::vector<Port>>(static_cast<Id>(width * depth));
    int x(float v) const { return std::clamp(static_cast<int>((v + grid.half_x()) / cell), 0, width - 1); }
    int z(float v) const { return std::clamp(static_cast<int>((v + grid.half_z()) / cell), 0, depth - 1); }
    void rebuild() {
        for (auto& bin : bins)
            bin.clear();
        for (Id e = 0; e < graph.edges.size(); ++e) {
            const auto& line = graph.edges[e].line;
            float s = 0;
            for (Id i = 0; i < line.size(); ++i) {
                auto p = line[i].xz;
                if (i) s += Vector2Distance(line[i - 1].xz, p);
                bins[static_cast<Id>(z(p.y) * width + x(p.x))].push_back({e, i, s});
            }
        }
    }
    bool visit(Vector2 p, float range, auto test) const {
        for (int j = z(p.y - range); j <= z(p.y + range); ++j)
            for (int i = x(p.x - range); i <= x(p.x + range); ++i)
                for (auto port : bins[static_cast<Id>(j * width + i)])
                    if (!test(port, Vector2DistanceSqr(p, site(graph, port).xz))) return false;
        return true;
    }
    Port closest(Vector2 p, float range, auto accept) const {
        Port result;
        float best = range * range;
        visit(p, range, [&](Port q, float d) {
            if (d < best && accept(q)) {
                result = q;
                best = d;
            }
            return true;
        });
        return result;
    }
    Port at(Vector2 p, float gap) const {
        return closest(p, 0.01f, [&](Port q) { return usable(graph, q, gap); });
    }
    std::size_t bytes() const {
        auto n = bins.capacity() * sizeof(bins.front());
        for (const auto& bin : bins)
            n += bin.capacity() * sizeof(Port);
        return n;
    }
};

void relax(const Graph& graph, std::vector<float>& cost, bool walking) {
    using Entry = std::pair<float, Id>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
    for (Id i = 0; i < cost.size(); ++i)
        if (std::isfinite(cost[i])) queue.emplace(cost[i], i);
    while (!queue.empty()) {
        const auto [distance, id] = queue.top();
        queue.pop();
        if (distance > cost[id]) continue;
        for (Id e : graph.nodes[id].incident) {
            const auto& edge = graph.edges[e];
            if (!walking && pedestrian(edge.kind)) continue;
            const Id next = edge.from == id ? edge.to : edge.from;
            const float candidate = distance + edge.distance;
            if (candidate >= cost[next]) continue;
            cost[next] = candidate;
            queue.emplace(candidate, next);
        }
    }
}

float offset(const Graph& graph, Port port) {
    const auto& line = graph.edges[port.edge].line;
    float length = 0;
    for (Id i = 1; i <= port.sample; ++i)
        length +=
            std::hypot(Vector2Distance(line[i - 1].xz, line[i].xz), line[i].height - line[i - 1].height);
    return length;
}

std::vector<float> from_port(const Graph& graph, Port a) {
    const auto& edge = graph.edges[a.edge];
    std::vector<float> cost(graph.nodes.size(), blocked);
    cost[edge.from] = offset(graph, a);
    cost[edge.to] = edge.distance - cost[edge.from];
    relax(graph, cost, true);
    return cost;
}

float distance_to(const Graph& graph, std::span<const float> cost, Port a, Port b) {
    const auto& edge = graph.edges[b.edge];
    const float s = offset(graph, b);
    float best = std::min(cost[edge.from] + s, cost[edge.to] + (edge.distance - s));
    if (a.edge == b.edge) best = std::min(best, std::abs(offset(graph, a) - s));
    return best;
}

struct Builder {
    const terrain::Field& field;
    terrain::Seed seed;
    District& district;
    Graph& graph = district.graph;
    Index index{graph, field.grid()};

    struct Ray {
        Vector2 start, delta;
        float eye;
    };
    std::vector<Ray> views{};

    void reserve_views() {
        const auto terrace = terrain::coast.terraces.front();
        for (auto origin : {terrace.center, terrace.center - Vector2{0, terrace.radius}}) {
            const float eye = field.sample(origin.x, origin.y).height + 1.65f;
            for (float x = -field.grid().half_x(); x <= field.grid().half_x(); x += 10) {
                const Vector2 target{x, -165};
                bool visible = true;
                for (int i = 1; i < 500; ++i) {
                    const float t = static_cast<float>(i) / 500;
                    const auto p = Vector2Lerp(origin, target, t);
                    if (field.sample(p.x, p.y).height > std::lerp(eye, terrain::coast.plain, t)) {
                        visible = false;
                        break;
                    }
                }
                if (visible) views.push_back({origin, target - origin, eye});
            }
        }
    }

    // A filled shoulder downhill of a contour street can obscure a distant stretch of the avenue.
    bool obscures(Point p, float half) const {
        if (p.xz.y <= terrain::coast.foot || p.xz.y > terrain::coast.terraces.front().center.y) return false;
        for (auto ray : views) {
            const auto v = p.xz - ray.start;
            const auto t = Vector2DotProduct(v, ray.delta) / Vector2LengthSqr(ray.delta);
            if (t < 0 || t >= 1 || p.height + 0.12f < std::lerp(ray.eye, terrain::coast.plain, t)) continue;
            if (Vector2LengthSqr(v - ray.delta * t) < (half + 3) * (half + 3)) return true;
        }
        return false;
    }

    // Each corridor has samples at most 0.8 m apart. Allow overlap only at the two intended mouths.
    bool clear(std::span<const Point> line, Design design, bool foot, Port a, Port b) const {

        int frontage = 0;
        for (Id i = 0; i < line.size(); ++i) {
            auto p = line[i].xz;
            if (obscures(line[i], design.width / 2)) return false;
            if (!index.visit(p, 20, [&](Port q, float d) {
                    const auto& e = graph.edges[q.edge];
                    const float sum = (design.width + e.design.width) * 0.5f;
                    const float gap = foot ? (pedestrian(e.kind) ? 13.f : 2.8f) : 7.f;
                    if (d >= (sum + gap) * (sum + gap)) return true;
                    const auto other = site(graph, q).xz;
                    for (auto port : {a, b}) {
                        if (port.edge == missing) continue;
                        if (q.edge != port.edge) {
                            auto node = endpoint(graph, port);
                            if (node == missing || (node != e.from && node != e.to)) continue;
                            port = {q.edge, node == e.from ? 0 : e.line.size() - 1,
                                    node == e.from ? 0 : e.length};
                        }
                        const auto junction = site(graph, port).xz;
                        const float apron = 1.55f * (sum + gap);
                        if (std::abs(q.along - port.along) < apron * 1.1f &&
                            Vector2DistanceSqr(other, junction) < apron * apron &&
                            Vector2DistanceSqr(p, junction) < apron * apron) {
                            if (d < 1 && Vector2DistanceSqr(p, junction) > 4) return false;
                            return true;
                        }
                    }
                    return false;
                }))
                return false;
            if (foot || !i || i % 4 != 0) continue;
            const auto normal = left(Vector2Normalize(p - line[i - 1].xz));
            for (float side : {-10.f, 10.f}) {
                const auto plot = p + normal * side;
                if (field.grid().contains(plot.x, plot.y) && field.sample(plot.x, plot.y).grade() < 0.42f &&
                    index.visit(plot, 12, [&](Port q, float d) {
                        const float depth = 4 + graph.edges[q.edge].design.width / 2;
                        return d > depth * depth;
                    }))
                    ++frontage;
            }
        }
        return foot || frontage >= 3;
    }

    Id insert(Port a, Port b, Class kind, Design design, std::vector<Point> line) {
        const auto attach = [&](Port p) {
            Id node = endpoint(graph, p);
            return node != missing ? node : graph.split(p.edge, p.sample);
        };
        // On one edge split the later sample first so the earlier one stays in the head.
        Id from, to;
        if (a.edge == b.edge && a.sample < b.sample) {
            to = attach(b);
            from = attach(a);
        } else {
            from = attach(a);
            to = b.edge == missing ? graph.add(line.back()) : attach(b);
        }
        Id id = graph.connect({from, to, kind, design, std::move(line)});
        index.rebuild();
        return id;
    }

    bool grow_from(Port a, Class kind, Vector2 dir, float length, bool require_link) {
        const auto d = kind == Class::local ? local : lane;
        const auto start = site(graph, a);
        const auto grid = field.grid();
        std::vector<Vector2> raw{start.xz};
        Port b;
        const auto origin = dir;
        for (float s = 5; s <= length + 5; s += 5) {
            auto p = raw.back() + dir * 5;
            if (std::abs(p.x) > grid.half_x() - 10 || std::abs(p.y) > grid.half_z() - 10) break;
            if (s >= 15) {
                b = index.closest(p, 11, [&](Port q) {
                    auto v = site(graph, q).xz - raw.back();
                    return usable(graph, q, 13) &&
                           Vector2DistanceSqr(start.xz, site(graph, q).xz) > 18 * 18 &&
                           Vector2DotProduct(Vector2Normalize(v), dir) > 0.68f &&
                           departure(graph, q, Vector2Negate(dir), 0.79f);
                });
                if (b.edge != missing) {
                    if (raw.size() > 2) raw.pop_back();
                    raw.push_back(site(graph, b).xz);
                    break;
                }
                if (index.closest(p, 10, [](Port) { return true; }).edge != missing) break;
            }
            const auto nearest =
                index.closest(p, 65, [&](Port q) { return graph.edges[q.edge].kind < Class::local; });
            const auto guide = nearest.edge == missing
                                   ? guidance(field, p, {1, 0}, 65)
                                   : guidance(field, p, tangent(graph, nearest),
                                              Vector2Distance(p, site(graph, nearest).xz));
            auto axis = guide.axis;
            if (guide.hillside < 0.42f && std::abs(Vector2DotProduct(axis, dir)) < 0.66f) axis = left(axis);
            const auto next = align(axis, dir);
            const float turn = std::clamp(Vector2Angle(dir, next) * 0.46f, -0.36f, 0.36f);
            dir = Vector2Rotate(dir, turn);
            if (Vector2DotProduct(dir, origin) < 0.1f || guide.suitability < 0.065f ||
                std::abs(field.sample(p.x, p.y).directional(dir)) > d.limit + 0.07f)
                break;
            raw.push_back(p);
        }
        if (raw.size() < 3 || (b.edge == missing && (require_link || raw.size() < 6))) return false;
        const auto end = raw.back();
        const float h = b.edge == missing ? field.sample(end.x, end.y).height : site(graph, b).height;
        auto line = round_corners(raw, d, 0.8f, 4);
        const auto t = terrain::coast.terraces.front();
        const Disc reserve{t.center, t.radius + 6};
        const Request r{{start.xz}, {end}, d, {&reserve, 1}};
        Settings settings;
        settings.profile_window = 5;
        settings.routing.max_cross = kind == Class::local ? 0.46f : 0.54f;
        if (!departure(graph, a, Vector2Normalize(line[1].xz - start.xz), 0.77f) ||
            (b.edge != missing &&
             !departure(graph, b, Vector2Normalize(line[line.size() - 2].xz - end), 0.77f)) ||
            !build_profile(line, start.height, h, field, r, settings) ||
            !valid_path(line, field, r, settings) || !clear(line, d, false, a, b))
            return false;
        insert(a, b, kind, d, std::move(line));
        ++district.streets;
        district.loops += b.edge != missing;
        return true;
    }

    static bool useful(float old, float direct) {
        return std::isfinite(old) && old >= 2.1f * direct && old - direct >= 60;
    }

    bool shortcut(Port a, Port b, float before) {
        auto low = site(graph, a), high = site(graph, b);
        if (low.height > high.height) {
            std::swap(a, b);
            std::swap(low, high);
        }
        const float run = Vector2Distance(low.xz, high.xz);
        const auto axis = (high.xz - low.xz) / run;
        const float rise = high.height - low.height;
        const auto t = terrain::coast.terraces.front();
        const Disc reserve{t.center, t.radius + 6};
        std::vector<Point> line;
        std::optional<Stairway> stairs;
        const auto attempt = Clock::now();
        if (district.stairs.size() < 12 && rise > 2 && rise > 0.16f * run) {
            // Leave room for a level apron beyond the paved shoulder, including oblique entrances.
            const auto setback = [&](Port q) {
                float cosine = Vector2DotProduct(axis, tangent(graph, q));
                float sin =
                    endpoint(graph, q) != missing ? 1.f : std::sqrt(std::max(0.1f, 1 - cosine * cosine));
                return 4.9f + 0.5f * graph.edges[q.edge].design.width / sin;
            };
            for (float extra : {0.f, 1.5f, 3.f, 5.f}) {
                const float start = setback(a) + extra, stop = run - setback(b) - extra;
                if (stop - start < 2) break;
                const auto pad = [&](float s, Point node, float approach) {
                    const auto p = low.xz + axis * s;
                    const float h = field.sample(p.x, p.y).height;
                    const float delta = 0.24f * (approach - 3);
                    return Point{p, std::clamp(h, node.height - delta, node.height + delta)};
                };
                stairs = fit_stairs(pad(start, low, start), pad(stop, high, run - stop), stair.width);
                if (!stairs) continue;
                // Keep foundation edits outside every other centreline triangle.
                bool free = true;
                for (float s = -1.5f; s < stairs->run() + 2; s += 0.5f) {
                    auto p = stairs->at(s);
                    if (!index.visit(p, 5, [](Port, float d) { return d > 22; })) {
                        free = false;
                        break;
                    }
                }
                foundation(*stairs, field.grid(), [&](int x, int z, std::optional<float> h) {
                    if (h && (std::abs(field.vertex(x, z) - *h) > 2.1f ||
                              static_cast<float>(z) - field.grid().half_z() <= terrain::coast.foot))
                        free = false;
                });
                if (!free) {
                    stairs.reset();
                    continue;
                }
                const auto append = [&](Point end) {
                    const auto last = line.back();
                    const int count = static_cast<int>(std::ceil(Vector2Distance(last.xz, end.xz) / 0.7f));
                    for (int i = 1; i < count; ++i) {
                        const float u = static_cast<float>(i) / static_cast<float>(count);
                        line.push_back(
                            {Vector2Lerp(last.xz, end.xz, u), std::lerp(last.height, end.height, u)});
                    }
                    line.push_back(end);
                };
                line = {low};
                append({stairs->at(-3), stairs->low});
                for (int f = 0; f < stairs->flights; ++f) {
                    append({stairs->at(stairs->begin(f)), stairs->level(stairs->first(f))});
                    append({stairs->at(stairs->end(f)), stairs->level(stairs->first(f + 1))});
                }
                append({stairs->at(stairs->run() + 3), stairs->high});
                append(high);
                if (valid_path(line, field, {{low.xz}, {high.xz}, stair, {&reserve, 1}}, {}, 1.55f)) break;
                stairs.reset();
            }
            district.stair_ms += elapsed(attempt);
        }
        if (!stairs) {
            const auto begin = Clock::now();
            if (rise > 0.19f * run) return false;
            const std::array raw{low.xz, high.xz};
            line = round_corners(raw, passage, 0.8f, 0);
            const Request r{{low.xz}, {high.xz}, passage, {&reserve, 1}};
            const bool valid =
                build_profile(line, low.height, high.height, field, r, {}) && valid_path(line, field, r, {});
            district.path_ms += elapsed(begin);
            if (!valid) return false;
        }
        const auto d = stairs ? stair : passage;
        if (!clear(line, d, true, a, b)) return false;
        float length = 0;
        for (Id i = 1; i < line.size(); ++i)
            length +=
                std::hypot(Vector2Distance(line[i - 1].xz, line[i].xz), line[i].height - line[i - 1].height);
        if (!useful(before, length)) return false;
        auto id = insert(a, b, stairs ? Class::stair : Class::passage, d, std::move(line));
        district.shortcuts.push_back({id, before, before - length});
        if (stairs) district.stairs.push_back(*stairs);
        return true;
    }

    void walkways() {
        const auto start = Clock::now();
        std::vector<Port> ports;
        for (Id id = 0; id < graph.edges.size(); ++id) {
            const auto& e = graph.edges[id];
            float along = 0, next = 7 + variation(seed + 63, e.line.front().xz) * 3;
            for (Id i = 0; i < e.line.size(); ++i) {
                if (i) along += Vector2Distance(e.line[i - 1].xz, e.line[i].xz);
                Port p{id, i, along};
                if (!usable(graph, p, 7) || (endpoint(graph, p) == missing && along < next)) continue;
                ports.push_back(p);
                next = along + 5;
            }
        }
        struct Offer {
            Vector2 a, b;
            float score;
        };
        std::vector<Offer> ranked;
        for (Id i = 0; i < ports.size(); ++i) {
            const auto a = ports[i];
            const auto p = site(graph, a);
            std::vector<float> cost;
            for (Id j = 0; j < i; ++j) {
                const auto b = ports[j];
                const auto q = site(graph, b);
                const auto v = q.xz - p.xz;
                const float run = Vector2Length(v);
                if (run < 13 || run > 70 || !departure(graph, a, v / run, 0.78f) ||
                    !departure(graph, b, Vector2Negate(v / run), 0.78f))
                    continue;
                const float rise = std::abs(p.height - q.height);
                if (rise > 0.57f * run) continue;
                if (cost.empty()) cost = from_port(graph, a);
                const float old = distance_to(graph, cost, a, b);
                const float direct = std::hypot(run, rise);
                if (!useful(old, direct)) continue;
                const float view = std::clamp((p.height - q.height) * (-v.y / run), 0.f, 12.f);
                const float score = std::min(350.f, old - direct) + 9 * std::min(8.f, old / direct) +
                                    12 * std::min(rise, 12.f) + 360 * rise / run + 3 * view +
                                    variation(seed + 71, p.xz + q.xz);
                ranked.push_back({p.xz, q.xz, score});
            }
        }
        std::ranges::stable_sort(ranked, std::greater{}, &Offer::score);
        int tries = 0;
        for (auto offer : ranked) {
            if (district.shortcuts.size() >= 24 || tries++ >= 2400) break;
            const auto a = index.at(offer.a, 7), b = index.at(offer.b, 7);
            if (a.edge == missing || b.edge == missing) {
                ++district.rejected_paths;
                continue;
            }
            const float old = distance_to(graph, from_port(graph, a), a, b);
            const float run = Vector2Distance(offer.a, offer.b);
            if (!useful(old, run) || !shortcut(a, b, old)) ++district.rejected_paths;
        }
        district.analysis_ms = elapsed(start) - district.stair_ms - district.path_ms;
    }

    void survey() {
        const auto grid = field.grid();
        for (float z = 5 - grid.half_z(); z < grid.half_z(); z += 10)
            for (float x = 5 - grid.half_x(); x < grid.half_x(); x += 10) {
                const Vector2 p{x, z};
                auto q = index.closest(p, 65, [](Port) { return true; });
                auto dir = q.edge == missing ? Vector2{1, 0} : tangent(graph, q);
                float distance = q.edge == missing ? 65 : Vector2Distance(p, site(graph, q).xz);
                district.field.push_back({p, guidance(field, p, dir, distance), 0});
            }
    }
    void measure_depth() {
        for (auto& c : district.field) {
            c.depth = 30;
            index.visit(c.center, 38, [&](Port q, float d) {
                c.depth = std::min(c.depth, std::sqrt(d) - graph.edges[q.edge].design.width / 2);
                return true;
            });
        }
    }

    void grow(int generation) {
        struct Start {
            Vector2 p, dir;
            float score;
        };
        std::vector<Start> starts;
        for (const auto& e : graph.edges) {
            if ((generation == 0) != (e.kind < Class::local)) continue;
            const bool tram = e.kind == Class::tram;
            float station = 0, next = 15 + variation(seed + 7, e.line.front().xz) * 13;
            for (Id i = 1; i + 1 < e.line.size(); ++i) {
                auto p = e.line[i].xz;
                station += Vector2Distance(p, e.line[i - 1].xz);
                if (station < next || e.length - station < 14) continue;
                const auto dir = Vector2Normalize(e.line[i + 1].xz - e.line[i - 1].xz);
                const auto guide = guidance(field, p, dir, 0);
                const float jitter = variation(seed + 31, p);
                next = station + 20 + 12 * jitter + 13 * guide.hillside;
                for (float side : {-1.f, 1.f}) {
                    auto normal = left(dir) * side;
                    if (tram && normal.y < 0) continue;
                    const float score = variation(seed + 42, p + normal);
                    if (score > 0.38f + 0.6f * guide.suitability) continue;
                    Vector2 aim = align(guide.axis, normal);
                    if (guide.hillside < 0.5f && std::abs(Vector2DotProduct(aim, normal)) < 0.65f)
                        aim = align(left(guide.axis), normal);
                    const float bend = std::clamp(Vector2Angle(normal, aim), -0.75f, 0.75f);
                    auto out = Vector2Rotate(normal, 0.82f * bend + 0.16f * (jitter - 0.5f));
                    starts.push_back({p, out, score + 0.33f * (1 - guide.suitability)});
                }
            }
        }
        std::ranges::stable_sort(starts, {}, &Start::score);
        for (auto [p, dir, score] : starts) {
            if (district.streets >= 85) break;
            auto a = index.at(p, 14);
            if (a.edge == missing && score < 0.44f) {
                // An opposite departure can reuse the exact junction from this generation.
                a = index.closest(p, 0.01f, [&](Port q) {
                    auto node = endpoint(graph, q);
                    return node != missing && graph.nodes[node].incident.size() == 3;
                });
            }
            if (a.edge == missing) continue;
            auto kind = generation || score > 0.68f ? Class::lane : Class::local;
            const float len = variation(seed + 13, p + dir);
            if (!grow_from(a, kind, dir, generation ? 28 + len * 32 : 42 + len * 42,
                           generation && score > 0.29f))
                ++district.rejected;
        }
    }
};
} // namespace

std::vector<float> distances(const Graph& graph, Id start, bool walking) {
    std::vector<float> cost(graph.nodes.size(), roads::blocked);
    cost.at(start) = 0;
    relax(graph, cost, walking);
    return cost;
}

District grow(const terrain::Field& field, const Graph& primary, terrain::Seed seed) {
    District result;
    result.graph = primary;
    Builder builder{field, seed, result};
    const auto start = Clock::now();
    builder.index.rebuild();
    builder.survey();
    builder.reserve_views();
    result.field_ms = elapsed(start);
    builder.grow(0);
    builder.grow(1);
    result.growth_ms = elapsed(start) - result.field_ms;
    builder.walkways();
    const auto depth_start = Clock::now();
    builder.measure_depth();
    result.field_ms += elapsed(depth_start);
    result.index_bytes = builder.index.bytes();
    return result;
}
} // namespace streets

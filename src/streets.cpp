#include "streets.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <chrono>
#include <cmath>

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

float variation(terrain::Seed seed, Vector2 p) {
    seed ^= static_cast<unsigned>(std::lround(8 * p.x)) * 0x9e3779b9u;
    seed ^= static_cast<unsigned>(std::lround(8 * p.y)) * 0x85ebca6bu;
    seed = (seed ^ (seed >> 16)) * 0x7feb352du;
    seed = (seed ^ (seed >> 15)) * 0x846ca68bu;
    return static_cast<float>(seed >> 8) / 16777216;
}
} // namespace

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

struct Builder {
    const terrain::Field& field;
    terrain::Seed seed;
    District& district;
    Graph& graph = district.graph;
    Index index{graph, field.grid()};

    // Each corridor has samples at most 0.8 m apart. Allow overlap only at the two intended mouths.
    bool clear(std::span<const Point> line, Design design, bool foot, Port a, Port b) const {

        int frontage = 0;
        for (Id i = 0; i < line.size(); ++i) {
            auto p = line[i].xz;
            if (!index.visit(p, 20, [&](Port q, float d) {
                    const auto& e = graph.edges[q.edge];
                    const float sum = (design.width + e.design.width) * 0.5f;
                    const float gap = foot ? 1.2f : 7.f;
                    if (d >= (sum + gap) * (sum + gap)) return true;
                    const auto other = site(graph, q).xz;
                    for (auto port : {a, b}) {
                        if (q.edge != port.edge) continue;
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

District grow(const terrain::Field& field, const Graph& primary, terrain::Seed seed) {
    District result;
    result.graph = primary;
    Builder builder{field, seed, result};
    const auto start = Clock::now();
    builder.index.rebuild();
    builder.survey();
    result.field_ms = elapsed(start);
    builder.grow(0);
    builder.grow(1);
    builder.measure_depth();
    result.growth_ms = elapsed(start) - result.field_ms;
    result.index_bytes = builder.index.bytes();
    return result;
}
} // namespace streets

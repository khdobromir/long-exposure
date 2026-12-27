#include "parcels.hpp"

#include <chrono>

namespace parcels {
using roads::Class;
using streets::variation;
using Clock = std::chrono::steady_clock;

Quad Site::shape(float m) const {
    const float w = width / 2 - m;
    return {at(-w, m), at(w, m), at(w, rear(w) - m), at(-w, rear(-w) - m)};
}
Quad Site::approach() const {
    const float a = gate.x - gate.width / 2, b = gate.x + gate.width / 2;
    return {at(a, -clearance), at(b, -clearance), at(b, strip), at(a, strip)};
}

namespace {
constexpr int pitch = 8;
int columns(terrain::Grid g) {
    return (g.nx + pitch - 1) / pitch;
}
void visit(const Plan& plan, const Quad& shape, auto apply) {
    const Bounds b(shape);
    const int stride = columns(plan.map.grid);
    const auto lo = plan.bin(b.low), hi = plan.bin(b.high);
    for (int z = lo / stride; z <= hi / stride; ++z)
        for (int x = lo % stride; x <= hi % stride; ++x)
            apply(static_cast<Id>(z * stride + x));
}

bool occupied(const Plan& plan, const Quad& shape) {
    bool conflict = false;
    visit(plan, shape, [&](Id bin) {
        if (conflict) return;
        for (auto id : plan.bins[bin]) {
            const auto& other = plan.sites[id];
            if (overlaps(shape, other.shape()) || overlaps(shape, other.approach()) ||
                (other.garden && overlaps(shape, *other.garden))) {
                conflict = true;
                break;
            }
        }
    });
    return conflict;
}

Id corner(const Map& map, const Site& site) {
    for (float side : {-1.f, 1.f}) {
        Id adjacent = roads::missing;
        for (float depth : {1.f, 3.f}) {
            const auto p = site.at(side * (site.width / 2 + 2.5f), depth);
            if (!map.grid.contains(p.x, p.y)) break;
            const auto id = map.at(std::clamp(static_cast<int>(p.x + map.grid.half_x()), 0, map.grid.nx - 1),
                                   std::clamp(static_cast<int>(p.y + map.grid.half_z()), 0, map.grid.nz - 1))
                                .edge;
            if (id == roads::missing || id == site.edge) break;
            if (id == adjacent) return id;
            adjacent = id;
        }
    }
    return roads::missing;
}

struct Builder {
    Plan& plan;
    const terrain::Field& field;
    terrain::Seed seed;
    std::vector<Site> landings;

    void propose(Site s, float desired) {
        Reason why = Reason::space;
        const float initial = s.width;
        for (float width : {initial, initial * .78f, 5.1f}) {
            s.width = width;
            if (s.width < 5.1f) continue;
            const float min_depth = s.use == Use::hillside ? 7.f : 8.f;
            const float tilt = (variation(seed + 15, s.origin) - 0.5f) * std::min(s.width * 0.45f, 3.8f);
            for (float depth = desired;; depth = std::max(min_depth, depth - 2)) {
                const auto start = Clock::now();
                s.depth = depth;
                s.skew = depth <= min_depth ? 0 : tilt;
                const auto shape = s.shape();
                s.region = plan.map.region(shape);
                bool taken = s.region && occupied(plan, shape);
                plan.eligibility_ms +=
                    std::chrono::duration<double, std::milli>(Clock::now() - start).count();
                if (taken) why = Reason::occupied;
                if (s.region && !taken) {
                    auto failure = fit(s, field, plan, seed);
                    if (!failure && !occupied(plan, s.approach())) {
                        s.secondary = corner(plan.map, s);
                        // Include approaches and pad for a triangle diagonal and walking contact.
                        Bounds b(shape);
                        Bounds a(s.approach());
                        const auto low = Vector2Min(a.low, b.low) - Vector2{1.6f, 1.6f};
                        const auto high = Vector2Max(a.high, b.high) + Vector2{1.6f, 1.6f};
                        visit(plan, {low, low, high, high},
                              [&](Id bin) { plan.bins[bin].push_back(plan.sites.size()); });
                        ++plan.map.regions[static_cast<Id>(s.region - 1)].sites;
                        plan.sites.push_back(s);
                        return;
                    }
                    why = failure.value_or(Reason::access);
                }
                if (depth <= min_depth) break;
            }
        }
        plan.rejected.push_back({s.origin, why});
    }

    void subdivide(const roads::Edge& edge, Id id, const streets::Stairway* stair) {
        std::vector<float> stations(edge.line.size());
        for (Id k = 1; k < stations.size(); ++k)
            stations[k] = stations[k - 1] + Vector2Distance(edge.line[k - 1].xz, edge.line[k].xz);
        const auto point = [&](float t) {
            auto it = std::ranges::lower_bound(stations, t);
            if (it == stations.begin()) return edge.line.front().xz;
            if (it == stations.end()) return edge.line.back().xz;
            const auto k = static_cast<Id>(it - stations.begin());
            return Vector2Lerp(edge.line[k - 1].xz, edge.line[k].xz,
                               (t - stations[k - 1]) / (stations[k] - stations[k - 1]));
        };
        bool tram = edge.kind == Class::tram;
        for (int sign : {1, -1}) {
            const auto salt = seed + static_cast<unsigned>(sign) * 117u;
            const float end = stations.back() - 2;
            float next = 2;
            for (int n = 0; next + 5.1f <= end && n < 100; ++n) {
                float at = next;
                if (stair) {
                    if (n >= stair->flights - 1) break;
                    const float t = Vector2Distance(edge.line.front().xz, stair->start) + stair->end(n) +
                                    streets::Stairway::landing / 2;
                    at = t - 3;
                    if (at < next) continue;
                }
                const auto p = point(at);
                const auto ground = field.sample(p.x, p.y);
                const float u = variation(salt, p);
                const bool low = tram || p.y < -125;
                const bool hill =
                    !low && (ground.height > 14 || streets::pedestrian(edge.kind) || ground.grade() > .14f);
                const bool wide = u > 0.84f && !hill;
                float width = stair  ? 6.f
                              : low  ? (wide ? 10 + 25 * (u - .84f) : 5.4f + 3 * u)
                              : hill ? 5.5f + 3 * u
                                     : (wide ? 13 : 7) + 5 * u;
                const float remain = end - at;
                if (!stair) width = std::min(remain, width);
                if (!stair && remain - width < 4 && remain - width < 0.42f * width) width = remain;
                next = at + width;
                const auto a = point(at), b = point(next);
                const auto t = Vector2Normalize(b - a) * static_cast<float>(sign);
                const Vector2 inward{-t.y, t.x};
                const auto mid = point((at + next) / 2);
                const float bend = Vector2Distance((a + b) * .5f, mid);
                const float gap = stair ? 3.f : tram ? 2.08f : 1.88f + bend;
                const auto center = mid + inward * (edge.design.width / 2 + gap);
                if (bend > 1.3f || Vector2Distance(a, b) < width * .93f) {
                    plan.rejected.push_back({center, Reason::bend});
                    continue;
                }
                Site s{};
                s.id = (static_cast<std::uint64_t>(id) << 32) |
                       (static_cast<unsigned>(n) * 2u + (sign > 0 ? 1u : 0u));
                s.station = (at + next) / 2;
                s.edge = id;
                s.side = sign;
                s.tangent = t;
                s.inward = inward;
                s.origin = center;
                // Extend the surveyed path onto the near edge of the street.
                s.clearance = gap + std::min(edge.design.width / 2, 1.3f);
                s.width = width;
                s.use = low ? (wide ? Use::mixed : Use::shop) : hill ? Use::hillside : Use::house;
                s.vehicle = !tram && !streets::pedestrian(edge.kind);
                s.landing = stair != nullptr;
                if (stair && stair->flights >= 5) landings.push_back(s);
                if (variation(salt + 17, p) < (stair ? .24f : hill ? .13f : low ? .035f : .07f)) {
                    plan.rejected.push_back({center, Reason::gap});
                    continue;
                }
                const auto inland = field.sample(center.x, center.y);
                const float available = (hill  ? 10.f
                                         : low ? 16.f
                                               : 15.f) +
                                        .55f * (width - 7) - 9 * std::abs(inland.directional(inward));
                propose(s,
                        std::clamp(available + 4 * (variation(salt + 13, p) - .5f), hill ? 7.f : 8.f, 23.f));
            }
        }
    }
};
} // namespace

int Plan::bin(Vector2 p) const {
    const auto g = map.grid;
    const int x = std::clamp(static_cast<int>(p.x + g.half_x()), 0, g.nx - 1);
    const int z = std::clamp(static_cast<int>(p.y + g.half_z()), 0, g.nz - 1);
    return z / pitch * columns(g) + x / pitch;
}

const Site* Plan::platform(Vector2 p) const {
    for (auto id : near(p)) {
        const auto& site = sites[id];
        const auto [x, z] = site.local(p);
        if (std::abs(x) <= site.width / 2 - Site::strip && z >= Site::strip &&
            z <= site.rear(x) - Site::strip)
            return &site;
    }
    return nullptr;
}

Plan develop(const terrain::Field& field, const streets::District& district, terrain::Seed seed) {
    const auto start = Clock::now();
    Plan plan;
    plan.map = extract(field, district.graph);
    auto grid = field.grid();
    plan.bins.resize(static_cast<Id>(columns(grid) * ((grid.nz + pitch - 1) / pitch)));
    const auto begin = Clock::now();
    plan.land_ms = std::chrono::duration<double, std::milli>(begin - start).count();
    Builder builder{plan, field, seed, {}};
    // Secure landing access before allocating the adjoining residential edges.
    for (auto kind : {Class::tram, Class::stair, Class::collector, Class::residential, Class::local,
                      Class::lane, Class::passage}) {
        Id stair = 0;
        for (Id i = 0; i < district.graph.edges.size(); i++) {
            const auto& e = district.graph.edges[i];
            if (e.kind != kind) continue;
            builder.subdivide(e, i, kind == Class::stair ? &district.stairs.at(stair++) : nullptr);
        }
    }
    // Give small residual wedges to the adjoining plot without cutting the slope.
    for (Id i = 0; i < plan.sites.size(); ++i) {
        auto& s = plan.sites[i];
        if (s.use == Use::shop || variation(seed + 12, s.origin) > .54f) continue;
        const auto q = s.shape();
        const auto mid = Vector2Lerp(q[2], q[3], .5f);
        const auto extension = s.inward * (1.6f + 1.6f * variation(seed + 54, s.origin));
        for (auto pair : {std::pair{q[3], mid}, std::pair{mid, q[2]}}) {
            const auto [a, b] = pair;
            const Quad garden{a, b, b + extension, a + extension};
            if (plan.map.region(garden) != s.region || occupied(plan, garden)) continue;
            s.garden = garden;
            visit(plan, garden, [&](Id bin) {
                auto& ids = plan.bins[bin];
                if (std::ranges::find(ids, i) == ids.end()) ids.push_back(i);
            });
            break;
        }
    }
    // Give long descents a second chance at enclosure without displacing any earlier claim.
    for (auto s : builder.landings) {
        if (std::ranges::find(plan.sites, s.id, &Site::id) != plan.sites.end()) continue;
        s.origin -= s.inward * .15f;
        s.clearance -= .15f;
        builder.propose(s, 7.f);
    }
    auto before = Clock::now();
    plan.subdivision_ms = std::chrono::duration<double, std::milli>(before - begin).count() -
                          plan.eligibility_ms - plan.terrace_ms - plan.access_ms;
    build_walls(plan, field);
    plan.surface_ms = std::chrono::duration<double, std::milli>(Clock::now() - before).count();
    return plan;
}
} // namespace parcels

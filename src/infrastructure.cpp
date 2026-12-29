#include "building_mesh.hpp"
#include "region.hpp"

#include <stdexcept>

namespace buildings {
namespace {
using namespace infrastructure;
using parcels::Site;
using roads::Class;
using streets::variation;

Vector2 horizontal(Vector3 p) {
    return {p.x, p.z};
}
Vector2 left(Vector2 d) {
    return {-d.y, d.x};
}
parcels::Quad bounds(Vector2 p, float r) {
    const Vector2 e{r, r};
    return {p - e, p - e, p + e, p + e};
}
float distance_to(Vector2 p, Vector2 a, Vector2 b) {
    const auto d = b - a;
    return Vector2Distance(p,
                           a + d * std::clamp(Vector2DotProduct(p - a, d) / Vector2LengthSqr(d), 0.f, 1.f));
}

struct Chord {
    Vector2 a, b;
    Class kind;
    float half;
};

// A run crosses graph cuts, stopping at a change of class or a real fork.
struct Run {
    Class kind;
    float width;
    struct Sample {
        Vector2 p;
        float station;
        Id node;
    };
    std::vector<Sample> samples;
    std::vector<Id> supports;

    Vector2 at(float t) const {
        const auto it = std::ranges::lower_bound(samples, t, {}, &Sample::station);
        if (it == samples.begin()) return it->p;
        if (it == samples.end()) return samples.back().p;
        const auto& a = it[-1];
        return Vector2Lerp(a.p, it->p, (t - a.station) / (it->station - a.station));
    }
};

Vector2 outgoing(const roads::Edge& e, Id node) {
    const auto& path = e.line;
    return Vector2Normalize(e.from == node ? path[1].xz - path.front().xz
                                           : path[path.size() - 2].xz - path.back().xz);
}

std::vector<Run> routes(const roads::Graph& graph) {
    const auto next = [&](Id edge, Id node) {
        const auto& e = graph.edges[edge];
        const auto reverse = outgoing(e, node);
        float best = -.84f;
        Id result = roads::missing;
        for (auto id : graph.nodes[node].incident) {
            const auto& other = graph.edges[id];
            if (other.kind != e.kind) continue;
            float dot = Vector2DotProduct(reverse, outgoing(other, node));
            if (dot < best) {
                result = id;
                best = dot;
            }
        }
        return result;
    };
    std::vector<Run> runs;
    std::vector<bool> used(graph.edges.size());
    for (bool cycles : {false, true}) {
        for (Id i = 0; i < graph.edges.size(); ++i) {
            const auto& first = graph.edges[i];
            if (used[i] || first.kind == Class::tram) continue;
            Id node = first.from;
            if (!cycles && next(i, node) != roads::missing) {
                node = first.to;
                if (next(i, node) != roads::missing) continue;
            }
            Run run{first.kind, first.design.width, {{graph.nodes[node].site.xz, 0, node}}, {}};
            for (Id j = i; j != roads::missing && !used[j]; j = next(j, node)) {
                used[j] = true;
                const auto& e = graph.edges[j];
                const bool reverse = e.to == node;
                node = reverse ? e.from : e.to;
                for (Id k = 1; k < e.line.size(); ++k) {
                    auto p = e.line[reverse ? e.line.size() - 1 - k : k].xz;
                    const auto& last = run.samples.back();
                    run.samples.push_back({p, last.station + Vector2Distance(p, last.p),
                                           k + 1 == e.line.size() ? node : roads::missing});
                }
            }
            runs.push_back(std::move(run));
        }
    }
    std::ranges::stable_sort(runs, {}, &Run::kind);
    return runs;
}

struct Planner {
    const terrain::Field& field;
    const parcels::Plan& plan;
    const Layout& town;
    const roads::Graph& graph;
    terrain::Seed seed;
    Network& net;
    std::vector<std::vector<Chord>> roads_at;
    std::vector<std::vector<Id>> nearby;
    std::vector<roads::Point> views;
    Vector2 paths;
    float avenue{};

    Planner(const terrain::Field& ground, Layout& layout, const streets::District& district,
            terrain::Seed key)
        : field(ground), plan(*field.development()), town(layout), graph(district.graph), seed(key),
          net(layout.utilities), roads_at(plan.bins.size()), nearby(plan.bins.size()),
          paths(layout.approaches) {
        net.bins.resize(plan.bins.size());
        for (const auto& e : graph.edges) {
            const float half = e.design.width / 2;
            if (e.kind == Class::tram) avenue = e.line.front().xz.y;
            for (Id i = 1; i < e.line.size(); ++i) {
                const auto a = e.line[i - 1].xz, b = e.line[i].xz;
                plan.visit(bounds((a + b) * .5f, half + 1 + Vector2Distance(a, b) * .5f),
                           [&](Id id) { roads_at[id].push_back({a, b, e.kind, half}); });
            }
        }
        const auto hill = terrain::coast.terraces.front();
        for (auto p : {hill.center, hill.center - Vector2{0, hill.radius}, layout.lookout})
            views.push_back({p, field.ground(p.x, p.y) + 1.65f});
        if (!district.stairs.empty()) {
            const auto& s = *std::ranges::max_element(district.stairs, {}, &streets::Stairway::run);
            for (auto p : {s.at(s.run() + 1), s.at(.45f * s.run())})
                views.push_back({p, field.ground(p.x, p.y) + 1.65f});
            if (s.flights > 1) {
                const auto p = s.at(s.begin(s.flights / 2) - s.landing / 2);
                views.push_back({p, field.ground(p.x, p.y) + 1.65f});
            }
        }
    }

    Id bin(Vector2 p) const { return static_cast<Id>(plan.bin(p)); }
    bool pavement(Vector2 p, float margin, bool vehicles = false, bool omit_tram = false) const {
        for (auto c : roads_at[bin(p)]) {
            if ((vehicles && streets::pedestrian(c.kind)) || (omit_tram && c.kind == Class::tram)) continue;
            if (distance_to(p, c.a, c.b) < c.half + margin) return true;
        }
        return false;
    }

    // Keep nearby hardware below the continuous opening toward the water.
    float ceiling(Vector2 p, float reach = .19f) const {
        float limit = roads::blocked;
        for (auto view : views) {
            const float t = (view.xz.y - p.y) / (view.xz.y + 420);
            if (t > 0 && t < reach && std::abs(p.x - view.xz.x * (1 - t)) < 200 * t + 1.5f)
                limit = std::min(limit, view.height * (1 - t) - .32f);
        }
        return limit;
    }

    bool free_base(const Support& s) const {
        const auto p = s.base;
        const float r = s.radius;
        if (std::abs(p.x) > field.grid().half_x() - .6f || std::abs(p.y) > field.grid().half_z() - .6f)
            return false;
        const auto hill = terrain::coast.terraces.front();
        if (Vector2Distance(p, hill.center) < hill.radius + 20) return false;
        if (s.kind != Kind::mast && s.kind != Kind::lamp && p.y < avenue + 8.8f) return false;
        if (p.y < avenue && (std::abs(p.x - paths.x) < 2.05f || std::abs(p.x - paths.y) < 2.05f))
            return false;
        if (pavement(p, r + .31f, false, s.kind == Kind::mast)) return false;
        if (s.kind != Kind::mast && s.ground + s.height > ceiling(p)) return false;
        for (auto i : nearby[bin(p)])
            if (Vector2Distance(p, net.supports[i].base) < (s.kind == Kind::mirror ? 3.f : 8.f)) return false;
        for (auto i : plan.near(p)) {
            const auto& site = plan.sites[i];
            const auto q = site.local(p);
            if (std::abs(q.x) < site.width / 2 + r + .55f && q.y > -r - .55f &&
                q.y < site.rear(q.x) + r + .55f)
                return false;
            if (q.y >= -site.clearance - r - .35f && q.y < Site::strip &&
                std::abs(q.x - site.gate.x) < site.gate.width / 2 + r + .35f)
                return false;
        }
        bool blocked = false;
        plan.visit(bounds(p, 1.04f), [&](Id k) {
            for (auto id : town.bins[k]) {
                const auto& w = town.boundaries[id];
                if (distance_to(p, w.a, w.b) < r + w.half + .64f) blocked = true;
            }
        });
        if (blocked) return false;
        for (float x : {-r, 0.f, r})
            for (float z : {-r, 0.f, r}) {
                const auto sample = field.sample(p.x + x, p.y + z);
                if (std::abs(sample.height - s.ground) > .145f || sample.grade() > .57f) return false;
            }
        return true;
    }

    Id place(Support s) {
        const auto id = net.supports.size();
        net.supports.push_back(s);
        plan.visit(bounds(s.base, 8), [&](Id b) { nearby[b].push_back(id); });
        return id;
    }

    // One cross wire per station. The contact pair runs through every junction.
    void tram() {
        const float limit = field.grid().half_x() - 1;
        const int count = static_cast<int>(std::round(2 * limit / 28));
        Id previous = roads::missing;
        for (int i = 0; i <= count; ++i) {
            const float target = std::lerp(-limit, limit, static_cast<float>(i) / static_cast<float>(count));
            bool fitted = false;
            for (int k = 0; k <= 56 && !fitted; ++k) {
                const float x = target + static_cast<float>((k + 1) / 2) * (k % 2 ? .5f : -.5f);
                const auto mast = [&](float side) {
                    const Vector2 p{x, avenue + side * 6.55f};
                    return Support{Kind::mast,
                                   p,
                                   {0, -side},
                                   field.ground(p.x, p.y),
                                   7.4f,
                                   .128f,
                                   (i % 2 == 0) == (side > 0)};
                };
                auto a = mast(-1), b = mast(1);
                if (!free_base(a) || !free_base(b)) continue;
                Id id = place(a);
                place(b);
                net.spans.push_back({Line::suspension, id, id + 1, a.at(cross_height), b.at(cross_height),
                                     messenger_drop, .018f, 8});
                if (previous != roads::missing) {
                    // One feeder on the shop side, clear of the pantograph and cross-span hardware.
                    net.spans.push_back({Line::communication, previous, id,
                                         net.supports[previous].at(6.6f, -.21f), a.at(6.6f, -.21f), .47f,
                                         .024f, 7});
                    for (float side : {-1.f, 1.f}) {
                        const auto clamp = [&](Id pair) {
                            const auto& post = net.supports[pair];
                            return post.at(contact_height, avenue + side * roads::track_offset - post.base.y);
                        };
                        net.spans.push_back(
                            {Line::contact, previous, id, clamp(previous), clamp(id), .026f, .019f, 4});
                    }
                }
                previous = id;
                fitted = true;
            }
            if (!fitted) throw std::runtime_error("No clear tram suspension station");
        }
    }

    void waterfront() {
        for (float x : {paths.x, paths.y}) {
            for (float sign : {-1.f, 1.f}) {
                const Vector2 p{x + 2.18f * sign, -196};
                Support lamp{Kind::lamp, p, {-sign, 0}, field.sample(p.x, p.y).height, 4.35f, .078f, true};
                if (!free_base(lamp)) continue;
                place(lamp);
                break;
            }
        }
    }

    bool obstructed(Vector2 p, float y, Id owner) const {
        for (auto id : plan.near(p)) {
            const auto& s = plan.sites[id];
            const auto q = s.local(p);
            if (std::abs(q.x) > s.width / 2 + .5f || q.y < -.5f || q.y > s.rear(q.x) + .5f) continue;
            bool hit = false;
            town.lots[id].solids([&](Rect rect, float low, float high) {
                const float pad = id == owner ? .14f : .40f;
                if (y >= s.level + low - pad && y <= s.level + high + pad && q.x > rect.left - pad &&
                    q.x < rect.right + pad && q.y > rect.front - pad && q.y < rect.back + pad)
                    hit = true;
            });
            if (hit) return true;
        }
        return false;
    }

    bool clear(const Span& span) const {
        const bool service = span.line == Line::service;
        const auto start = horizontal(span.a), end = horizontal(span.b);
        const auto length = Vector2Distance(start, end);
        // Low service drops can skim a raised pad corner between street-scale samples.
        const int steps = static_cast<int>(std::ceil(length / (service ? .10f : .42f)));
        const auto safe = [&](float t) {
            const auto v = span.point(t);
            const auto p = horizontal(v);
            float room = v.y - field.ground(p.x, p.y);
            if (room < 3.45f || (room < 5.05f && pavement(p, .28f, true))) return false;
            const bool shop = service && net.supports[span.from].kind == Kind::mast;
            if ((shop ? p.y > avenue - 6.5f : p.y < avenue + 8.15f) ||
                obstructed(p, v.y, service ? span.to : roads::missing))
                return false;
            if (v.y > ceiling(p)) return false;
            for (Id i : nearby[bin(p)]) {
                if (i == span.from || (!service && i == span.to)) continue;
                const auto& post = net.supports[i];
                if (v.y < post.ground + post.height + .32f && Vector2Distance(p, post.base) < 1.65f)
                    return false;
            }
            return true;
        };
        const float minimum = .5f + (span.a.y - span.b.y) / (8 * span.sag);
        if (minimum > 0 && minimum < 1 && !safe(minimum)) return false;
        for (int i = 0; i <= steps; ++i)
            if (!safe(static_cast<float>(i) / static_cast<float>(steps))) return false;
        return true;
    }

    // Carry phase order around bends. A perpendicular spur taps the lower bundle.
    bool join(Id from, Id to, bool branch) {
        auto& a = net.supports[from];
        auto& b = net.supports[to];
        const float d = Vector2Distance(a.base, b.base);
        if (d > (branch ? 27.f : 37.f) || d < 7.9f || a.links >= 4 || b.links >= 4) return false;
        const int segments = std::max(4, static_cast<int>(std::ceil(d / 3.5f)));
        const float slack = std::clamp(.00105f * d * d, .13f, 1.05f);
        const auto link = [&](Line line, float h, float x, float sag, float radius) {
            return Span{line, from, to, a.at(h, x), b.at(h, x), sag, radius, segments};
        };
        const auto lower = link(Line::communication, bundle, branch ? 0.f : .22f, slack, .025f);
        if (!clear(lower)) return false;
        const auto count = net.spans.size();
        if (!branch && std::min(a.height, b.height) >= 8.6f && Vector2DotProduct(a.facing, b.facing) > .05f) {
            for (float x : conductors) {
                const Span phase{
                    Line::power,  from,  to,      a.at(a.height - .20f, x), b.at(b.height - .20f, x),
                    .57f * slack, .014f, segments};
                if (!clear(phase)) {
                    net.spans.resize(count);
                    break;
                }
                net.spans.push_back(phase);
            }
            if (net.spans.size() > count) a.primary = b.primary = true;
        }
        net.spans.push_back(lower);
        if (!branch) {
            const auto second = link(Line::communication, bundle + .47f, .27f, .78f * slack, .017f);
            if (clear(second)) net.spans.push_back(second);
        }
        ++a.links;
        ++b.links;
        return true;
    }

    void distribute() {
        auto runs = routes(graph);
        std::vector<std::vector<Id>> junctions(graph.nodes.size());
        for (auto& run : runs) {
            const auto end = run.samples.back().station;
            const bool minor = run.kind >= Class::lane;
            const bool walk = streets::pedestrian(run.kind);
            const auto key = seed + 391u;
            if (walk && end < 30) continue;
            if (run.kind == Class::passage && variation(key, run.at(0)) < .64f) continue;
            const int count =
                std::max(1, 1 + static_cast<int>(std::round((end - 14) / (minor ? 22.f : 25.f))));
            float side = variation(key + 1, run.at(0)) > .5f ? 1.f : -1.f;
            const float verge = run.width / 2 + (run.kind == Class::stair ? 1.32f : .64f);
            for (int i = 0; i < count; ++i) {
                const float target =
                    count == 1
                        ? end * .5f
                        : std::lerp(7.f, end - 7, static_cast<float>(i) / static_cast<float>(count - 1));
                bool found = false;
                for (float sign : {side, -side}) {
                    for (float shift : {0.f, 1.8f, -1.8f, 3.8f, -3.8f, 6.f, -6.f}) {
                        const auto t = target + shift;
                        if (t < 2 || t > end - 2) continue;
                        const auto facing = left(Vector2Normalize(run.at(t + 2) - run.at(t - 2))) * sign;
                        const auto p = run.at(t) - facing * verge;
                        const float ground = field.sample(p.x, p.y).height;
                        Support post{Kind::pole, p, facing, ground, upper + .2f, .17f};
                        // Where only the crown interrupts a long opening, use a short crossarm pole.
                        const float clearance = ceiling(p, .5f) - ground;
                        if (clearance < post.height && clearance >= 8.6f)
                            post.height = 8.6f;
                        else if (post.height + ground > ceiling(p))
                            post.height = bundle + .76f;
                        if (!free_base(post)) continue;
                        if (walk && plan.near(p).empty() && run.kind != Class::stair) continue;
                        run.supports.push_back(place(post));
                        side = sign;
                        found = true;
                        break;
                    }
                    if (found) break;
                }
            }
        }
        for (const auto& run : runs) {
            for (Id i = 1; i < run.supports.size(); ++i)
                join(run.supports[i - 1], run.supports[i], false);
            for (const auto& s : run.samples) {
                if (s.node == roads::missing || graph.nodes[s.node].incident.size() < 2) continue;
                float best = 18;
                Id id = roads::missing;
                for (auto i : run.supports) {
                    const float d = Vector2Distance(net.supports[i].base, s.p);
                    if (d < best) {
                        best = d;
                        id = i;
                    }
                }
                if (id != roads::missing) junctions[s.node].push_back(id);
            }
        }
        for (const auto& ids : junctions) {
            for (Id k = 1; k < ids.size(); ++k)
                join(ids[0], ids[k], true);
        }

        for (auto& s : net.supports) {
            if (s.kind != Kind::pole) continue;
            const auto v = variation(seed + 413, s.base);
            if (!s.links) {
                // An isolated end can light a gate or path, but needs no distribution hardware.
                if (v < .55f || plan.near(s.base).empty()) continue;
                s.kind = Kind::lamp;
                s.height = 4.25f;
                s.radius = .071f;
            } else if (!s.primary)
                s.height = bundle + .76f;
            s.lamp = s.kind == Kind::lamp || v < .55f;
            // Keep bulky tanks out of the distant water band even on a full-height junction pole.
            s.transformer = s.primary && s.height > upper && s.ground + 8.76f < ceiling(s.base, .5f) &&
                            (s.links > 2 || (s.links == 2 && variation(seed + 414, s.base) < .24f));
            s.sleeve = s.kind == Kind::pole && variation(seed + 415, s.base) < .48f;
        }
    }

    void service() {
        for (Id id = 0; id < plan.sites.size(); ++id) {
            const auto& b = town.lots[id];
            if (b.view_gap || b.floors < 2 || b.family >= Family::commercial || b.variation(420) < .18f)
                continue;
            const auto& s = plan.sites[id];
            float best = 18;
            Span selected{};
            // The bay generator leaves at least 16 cm of solid wall beside a corner.
            for (float x : {b.upper.left + .096f, b.upper.right - .096f}) {
                if (b.balcony.width() > 0 && x > b.balcony.left - .22f && x < b.balcony.right + .22f)
                    continue;
                const auto p = s.at(x, b.upper.front - .26f);
                const Vector3 anchor{p.x, s.level + b.first + 1.62f, p.y};
                plan.visit(bounds(p, best), [&](Id bin_id) {
                    for (auto i : net.bins[bin_id]) {
                        auto& post = net.supports[i];
                        const bool shop = post.kind == Kind::mast && post.facing.y > 0 && s.origin.y < avenue;
                        if ((!shop && post.kind != Kind::pole) || post.drops >= 2) continue;
                        const auto local = s.local(post.base);
                        const auto d = Vector2Distance(post.base, p);
                        if (d >= best || d < 2 || b.upper.front - local.y < .46f * d) continue;
                        const float h = (shop ? 5.8f : tap) - .24f * static_cast<float>(post.drops);
                        Span wire{Line::service, i, id, post.at(h), anchor, .024f * d, .012f, 5};
                        if (!clear(wire)) continue;
                        selected = wire;
                        best = d;
                    }
                });
            }
            if (best < 18) {
                ++net.supports[selected.from].drops;
                net.spans.push_back(selected);
            }
        }
    }

    void mirrors() {
        for (Id node = 0; node < graph.nodes.size(); ++node) {
            const auto& n = graph.nodes[node];
            const auto p = n.site.xz;
            if (n.incident.size() < 3 || variation(seed + 511, p) > .46f) continue;
            bool found = false;
            for (auto i : n.incident)
                for (auto j : n.incident) {
                    const auto& e = graph.edges[i];
                    const auto& other = graph.edges[j];
                    if (found || i == j || e.kind < Class::local || other.kind == Class::tram ||
                        streets::pedestrian(other.kind))
                        continue;
                    const auto a = outgoing(e, node), b = outgoing(other, node);
                    if (std::abs(Vector2DotProduct(a, b)) > .62f) continue;
                    // Probe the sight triangle between two approaching observers.
                    bool blind = false;
                    for (int k = 2; k < 9; ++k) {
                        auto q = p + a * static_cast<float>(k) + b * static_cast<float>(11 - k);
                        if (field.ground(q.x, q.y) > n.site.height + 1.28f ||
                            obstructed(q, n.site.height + 1.3f, roads::missing))
                            blind = true;
                    }
                    if (!blind) continue;
                    for (float sign : {-1.f, 1.f}) {
                        const auto center = p - a * (other.design.width / 2 + .92f) +
                                            b * (sign * (e.design.width / 2 + .75f));
                        const auto facing = Vector2Normalize(Vector2Normalize(p + a * 8 - center) +
                                                             Vector2Normalize(p + b * 10 - center));
                        Support mirror{Kind::mirror, center, facing, field.sample(center.x, center.y).height,
                                       2.88f,        .055f};
                        if (!free_base(mirror)) continue;
                        place(mirror);
                        found = true;
                        break;
                    }
                }
        }
    }
};
} // namespace

void connect_streets(Layout& layout, const terrain::Field& field, const streets::District& district,
                     terrain::Seed seed) {
    layout.lookout = coast::viewpoint(field, &layout);
    layout.approaches = coast::approaches(field.development());
    auto& net = layout.utilities;
    Planner builder{field, layout, district, seed};
    builder.tram();
    builder.waterfront();
    builder.distribute();
    builder.mirrors();
    // Compact disconnected candidates before publishing IDs to the collision grid.
    std::vector<Id> index(net.supports.size());
    Id n = 0;
    for (Id i = 0; i < net.supports.size(); ++i) {
        auto s = net.supports[i];
        if (s.kind == Kind::pole && !s.links) continue;
        index[i] = n;
        net.supports[n] = s;
        field.development()->visit(bounds(s.base, .55f), [&](Id bin) { net.bins[bin].push_back(n); });
        ++n;
    }
    net.supports.resize(n);
    for (auto& span : net.spans) {
        span.from = index[span.from];
        span.to = index[span.to];
    }
    for (auto& ids : builder.nearby)
        ids.clear();
    for (Id i = 0; i < n; ++i)
        field.development()->visit(bounds(net.supports[i].base, 2),
                                   [&](Id b) { builder.nearby[b].push_back(i); });
    builder.service();
}
} // namespace buildings

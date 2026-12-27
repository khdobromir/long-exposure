#include "roads.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace roads {
namespace {
void measure(Edge& edge) {
    edge.length = edge.peak_grade = edge.distance = 0;
    edge.min_radius = blocked;
    const auto& line = edge.line;
    for (Id i = 1; i < line.size(); ++i) {
        const auto a = line[i - 1], b = line[i];
        const float run = Vector2Distance(a.xz, b.xz);
        edge.length += run;
        edge.distance += std::hypot(run, b.height - a.height);
        edge.peak_grade = std::max(edge.peak_grade, std::abs(b.height - a.height) / run);
        if (i + 1 < line.size())
            edge.min_radius = std::min(edge.min_radius, radius(a.xz, b.xz, line[i + 1].xz));
    }
}

// Keep short, nearly level landings at junctions. Leave room for
// interpolation error when the road crosses the terrain triangulation.
void ease_junctions(Graph& graph, const terrain::Field& field, const Settings& settings) {
    for (auto& edge : graph.edges) {
        auto landing = [&](Id node) {
            const auto& incident = graph.nodes[node].incident;
            return incident.size() > 2 ||
                   (incident.size() == 2 && graph.edges[incident[0]].kind != graph.edges[incident[1]].kind);
        };
        auto line = edge.line;
        const float limit = edge.design.limit * 0.91f;
        const float start = line.front().height, end = line.back().height;
        if (std::abs(end - start) > limit * edge.length) continue;
        float along = 0;
        for (Id i = 1; i + 1 < line.size(); ++i) {
            const auto a = line[i - 1];
            const float run = Vector2Distance(line[i].xz, a.xz);
            along += run;
            const float left = edge.length - along;
            float h = line[i].height;
            const auto ease = [&](float ground, float distance) {
                const float t = std::min(1.f, distance / 7);
                return std::lerp(ground, h, t * t * (3 - 2 * t));
            };
            if (landing(edge.from)) h = ease(start, along);
            if (landing(edge.to)) h = ease(end, left);
            h = std::clamp(h, end - left * limit, end + left * limit);
            line[i].height = std::clamp(h, a.height - run * limit, a.height + run * limit);
        }
        // Only heights changed. Retain the validated profile if a landing
        // would require excessive excavation or fill.
        const Request r{{line.front().xz}, {line.back().xz}, edge.design, {}, {}, edge.kind == Class::tram};
        if (valid_path(line, field, r, settings)) {
            edge.line = std::move(line);
            measure(edge);
        }
    }
}

void visit(const Graph& graph, Id start, std::vector<bool>& seen) {
    std::vector<Id> stack{start};
    seen[start] = true;
    while (!stack.empty()) {
        const Id id = stack.back();
        stack.pop_back();
        for (Id index : graph.nodes[id].incident) {
            const auto& e = graph.edges[index];
            const Id next = e.from == id ? e.to : e.from;
            if (!seen[next]) stack.push_back(next);
            seen[next] = true;
        }
    }
}
} // namespace

Id Graph::add(Point point) {
    nodes.push_back({point, {}});
    return nodes.size() - 1;
}

Id Graph::connect(Edge edge) {
    const Id id = edges.size();
    measure(edge);
    nodes.at(edge.from).incident.push_back(id);
    nodes.at(edge.to).incident.push_back(id);
    edges.push_back(std::move(edge));
    return id;
}

Id Graph::split(Id id, Id sample) {
    auto& e = edges.at(id);
    if (sample == 0 || sample >= e.line.size() - 1) throw std::invalid_argument("Split must be interior");
    const auto at = e.line.begin() + static_cast<std::ptrdiff_t>(sample);
    const Id junction = add(*at);
    Edge tail{junction, e.to, e.kind, e.design, {at, e.line.end()}};
    std::erase(nodes[e.to].incident, id);
    e.to = junction;
    nodes[junction].incident.push_back(id);
    e.line.erase(at + 1, e.line.end());
    measure(e);
    connect(std::move(tail));
    return junction;
}

bool Graph::connected(Id a, Id b) const {
    if (a >= nodes.size() || b >= nodes.size()) return false;
    std::vector<bool> seen(nodes.size());
    visit(*this, a, seen);
    return seen[b];
}

int Graph::components() const {
    int count = 0;
    std::vector<bool> seen(nodes.size());
    for (Id i = 0; i < nodes.size(); ++i)
        if (!seen[i]) {
            visit(*this, i, seen);
            ++count;
        }
    return count;
}

float Graph::length() const {
    float sum = 0;
    for (const auto& e : edges)
        sum += e.length;
    return sum;
}

Nearby nearest(const Graph& graph, Vector2 position) {
    Nearby result;
    for (Id id = 0; id < graph.edges.size(); ++id) {
        const auto& line = graph.edges[id].line;
        for (Id i = 1; i < line.size(); ++i) {
            const auto a = line[i - 1], b = line[i];
            const auto step = b.xz - a.xz;
            const float t =
                std::clamp(Vector2DotProduct(position - a.xz, step) / Vector2LengthSqr(step), 0.f, 1.f);
            const float distance = Vector2DistanceSqr(position, a.xz + step * t);
            if (distance < result.distance)
                result = {id, distance, (b.height - a.height) / Vector2Length(step)};
        }
    }
    result.distance = std::sqrt(result.distance);
    return result;
}

int Network::unresolved() const {
    return static_cast<int>(std::ranges::count(anchors, missing, &Anchor::node));
}

namespace {
using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// A proposed attachment is only materialized after both the search and refinement succeed.
struct Port {
    Point site{{}, blocked};
    Id node{missing}, edge{missing}, sample{};
};

struct Builder {
    const terrain::Field& field;
    const Settings& settings;
    Network result{};
    Graph& graph{result.graph};
    std::vector<Disc> protected_areas{}, occupied{};

    Port fresh(Vector2 xz) const { return {{xz, field.sample(xz.x, xz.y).height}}; }

    Terminal terminal(Port port, float width) const {
        Terminal t{port.site.xz};
        if (port.edge == missing && port.node == missing) return t;
        const auto& road =
            graph.edges[port.edge != missing ? port.edge : graph.nodes[port.node].incident.front()];
        const auto& line = road.line;
        if (port.edge != missing) {
            t.arms = {Vector2Normalize(line[port.sample - 1].xz - t.point),
                      Vector2Normalize(line[port.sample + 1].xz - t.point)};
        } else {
            t.arms[0] = Vector2Normalize(line[road.from == port.node ? 1 : line.size() - 2].xz - t.point);
        }
        t.apron = 1.5f * ((width + road.design.width) / 2 + settings.routing.setback);
        return t;
    }

    Id commit(Port p) {
        if (p.node != missing) return p.node;
        if (p.edge != missing) return graph.split(p.edge, p.sample);
        return graph.add(p.site);
    }

    // Favor a low grade through the junction and leave useful frontage on both sides.
    Id junction_sample(std::span<const Point> line, Vector2 target, float range) {
        const auto start = Clock::now();
        float best = blocked;
        Id sample = missing;
        for (Id i = 1; i + 1 < line.size(); ++i) {
            const auto p = line[i];
            if (Vector2Distance(p.xz, line.front().xz) < 20 || Vector2Distance(p.xz, line.back().xz) < 20)
                continue;
            const float slope = std::abs(line[i + 1].height - line[i - 1].height) /
                                Vector2Distance(line[i + 1].xz, line[i - 1].xz);
            const float distance = Vector2Distance(p.xz, target);
            const float score = distance + 80 * slope;
            if (score < best && distance < range) {
                best = score;
                sample = i;
            }
        }
        result.ms.anchors += elapsed(start);
        return sample;
    }

    Port junction(Id id, Vector2 target, float range = blocked) {
        const auto& line = graph.edges.at(id).line;
        const auto sample = junction_sample(line, target, range);
        return sample == missing ? Port{} : Port{line[sample], missing, id, sample};
    }

    // Rank construction sites in an authored neighborhood, with separated alternatives.
    std::vector<Port> sites(Vector2 target, float range, float desired) {
        const auto start = Clock::now();
        struct Candidate {
            float score;
            Port port;
        };
        std::vector<Candidate> ranked;
        const auto grid = field.grid();
        for (float z = -range; z <= range; z += 4)
            for (float x = -range; x <= range; x += 4) {
                const Vector2 p = target + Vector2{x, z};
                const float distance = Vector2Distance(target, p);
                if (distance > range || std::abs(p.x) > grid.half_x() - 12 ||
                    std::abs(p.y) > grid.half_z() - 12)
                    continue;
                if (std::ranges::any_of(protected_areas,
                                        [&](Disc d) { return Vector2Distance(p, d.center) < d.radius + 4; }))
                    continue;
                const auto sample = field.sample(p.x, p.y);
                const float score =
                    distance * 0.52f + sample.grade() * 42 + std::abs(sample.height - desired) * 2;
                ranked.push_back({score, fresh(p)});
            }
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.score < b.score; });
        std::vector<Port> options;
        for (auto candidate : ranked) {
            if (std::ranges::all_of(
                    options, [&](Port p) { return Vector2Distance(p.site.xz, candidate.port.site.xz) >= 8; }))
                options.push_back(candidate.port);
            if (options.size() == 4) break;
        }
        result.ms.anchors += elapsed(start);
        return options;
    }

    bool attempt(Port a, Port b, Class kind, Connection& link, const std::optional<Disc>& frontage) {
        const auto design = settings.classes[static_cast<Id>(kind)];
        const Request r{
            terminal(a, design.width), terminal(b, design.width), design, protected_areas, occupied,
            kind == Class::tram};
        const auto begin = Clock::now();
        auto path = route(field, r, settings.routing);
        result.ms.routing += elapsed(begin);
        ++result.searches;
        result.expanded += path.expanded;
        result.frontier = std::max(result.frontier, path.frontier);
        result.search_bytes = std::max(result.search_bytes, path.bytes);
        link.failure = path.failure;
        if (path.failure != Failure::none) {
            ++result.routing_failures;
            return false;
        }
        for (float window : {9.f, 5.f, 2.f, 0.f}) {
            const auto start = Clock::now();
            auto line = round_corners(path.points, design, settings.sample_spacing, window);
            result.ms.refinement += elapsed(start);
            const auto profile = Clock::now();
            const bool valid = build_profile(line, a.site.height, b.site.height, field, r, settings);
            result.ms.profile += elapsed(profile);
            const auto validation = Clock::now();
            const bool accepted = valid && valid_path(line, field, r, settings);
            result.ms.refinement += elapsed(validation);
            if (!accepted) {
                ++result.refinement_rejections;
                continue;
            }
            // Try another fork before a valid detour strands an intermediate destination.
            if (frontage && junction_sample(line, frontage->center, frontage->radius) == missing) break;
            const Id from = commit(a), to = commit(b);
            for (auto point : line)
                occupied.push_back({point.xz, design.width / 2});
            graph.connect({from, to, kind, design, std::move(line)});
            link.raw = std::move(path.points);
            return true;
        }
        ++result.geometry_failures;
        link.failure = Failure::geometry;
        return false;
    }

    Id branch(const char* name, Class kind, const std::vector<Port>& starts, const std::vector<Port>& ends,
              std::optional<Disc> frontage = {}) {
        auto& link = result.links.emplace_back(Connection{name, Failure::invalid, {}});
        for (auto a : starts)
            for (auto b : ends)
                if (a.site.height != blocked && b.site.height != blocked &&
                    attempt(a, b, kind, link, frontage))
                    return graph.edges.size() - 1;
        return missing;
    }
};
} // namespace

Network generate(const terrain::Field& field, const terrain::Landscape& land, const Settings& settings) {
    const auto start = Clock::now();
    if (land.curves.size() < 3 || land.terraces.empty() ||
        !(settings.sample_spacing >= 0.25f && settings.sample_spacing <= 1) ||
        !(settings.profile_window >= 0 && settings.profile_window <= 50))
        throw std::invalid_argument("Invalid road site");
    if (!(settings.routing.spacing >= 1 && settings.routing.spacing <= 100 && settings.shoulder > 0 &&
          settings.shoulder <= 20))
        throw std::invalid_argument("Invalid road settings");
    Builder builder{field, settings};
    auto& result = builder.result;
    auto& anchors = result.anchors;
    const auto grid = field.grid();
    const auto& ridge = land.curves[0];
    const auto& spur = land.curves[1];
    const auto& channel = land.curves[2];
    const auto terrace = land.terraces.front();
    for (auto t : land.terraces)
        builder.protected_areas.push_back({t.center, t.radius + settings.shoulder + 1});
    const float plain = (land.foot - grid.half_z()) / 2;
    const float relief = terrace.elevation - land.plain;
    const float step = settings.routing.spacing;
    const auto snap = [&](float v) { return std::round(v / step) * step; };
    anchors[west_gate].target = {-grid.half_x(), plain};
    anchors[east_gate].target = {grid.half_x(), plain};
    const float foot = land.foot + 0.2f * (land.crest - land.foot);
    // Look up-valley from candidate streets on the otherwise uniform plain.
    float best = blocked;
    for (float x = -grid.half_x() * 0.22f; x <= grid.half_x() * 0.22f; x += 4) {
        const auto sample = field.sample(x, foot);
        const float score = sample.height + 8 * sample.grade() + 0.04f * std::abs(x - channel.center(foot));
        if (score < best) {
            anchors[lower].target = {snap(x), plain};
            best = score;
        }
    }
    const float mouth = snap(channel.peak * 0.5f);
    anchors[valley].target = {snap(channel.center(mouth)), mouth};
    const float shoulder = snap(std::lerp(land.foot, ridge.peak, 0.48f));
    anchors[west].target = {snap(ridge.center(shoulder) - ridge.width * 0.18f), shoulder};
    anchors[east].target = {snap(spur.center(spur.peak)), snap(spur.peak + spur.width * 0.1f)};
    anchors[overlook].target = {snap(terrace.center.x - terrace.radius - 12), snap(terrace.center.y + 6)};
    result.ms.anchors = elapsed(start);
    auto& graph = builder.graph;
    const auto destination = [&](Place place, float range, float fraction) {
        return builder.sites(anchors[place].target, range, land.plain + relief * fraction);
    };
    const auto finish = [&]() {
        const auto now = Clock::now();
        ease_junctions(graph, field, settings);
        result.ms.profile += elapsed(now);
        auto& time = result.ms;
        time.network = elapsed(start) - time.anchors - time.routing - time.profile - time.refinement;
        return std::move(result);
    };
    const Id avenue = builder.branch("Tram avenue", Class::tram, {builder.fresh(anchors[west_gate].target)},
                                     {builder.fresh(anchors[east_gate].target)});
    if (avenue == missing) return finish();
    anchors[west_gate].node = graph.edges[avenue].from;
    anchors[east_gate].node = graph.edges[avenue].to;
    const Id collector =
        builder.branch("Valley", Class::collector, {builder.junction(avenue, anchors[lower].target)},
                       destination(valley, 20, 0.27f));
    if (collector == missing) return finish();
    anchors[lower].node = graph.edges[collector].from;
    const Id mouth_node = graph.edges[collector].to;
    anchors[valley].node = mouth_node;
    const Id east_avenue = graph.nodes[anchors[east_gate].node].incident.front();

    // Search downhill from the constrained terrace. Select the western
    // frontage on the continuous ascent, avoiding a forced corner at a waypoint.
    std::vector<Port> forks;
    for (float offset : {0.f, 28.f, -24.f})
        forks.push_back(builder.junction(collector, {channel.center(foot), foot + offset}));
    // Reserve room for the eastern approach. Otherwise a cheaper descent can
    // double back through the valley and seal off the opposite hill.
    builder.protected_areas.push_back({graph.nodes[mouth_node].site.xz, 0.3f * channel.width});
    const Disc ridge_site{anchors[west].target, .4f * ridge.width};
    const Id ascent = builder.branch("Ridge ascent", Class::residential, destination(overlook, 16, 0.98f),
                                     forks, ridge_site);
    builder.protected_areas.pop_back();
    Id western = missing;
    if (ascent != missing) {
        anchors[overlook].node = graph.edges[ascent].from;
        const auto marker = builder.junction(ascent, ridge_site.center, ridge_site.radius);
        anchors[west].node = builder.commit(marker);
        western = graph.edges.size() - 1;
    }

    const Id trunk = graph.nodes[mouth_node].incident.front();
    const Id eastern =
        builder.branch("East spur", Class::residential, {{graph.nodes[mouth_node].site, mouth_node}},
                       destination(east, 24, 0.83f));
    if (eastern != missing) anchors[east].node = graph.edges[eastern].to;

    // Secondary connections spend the remaining space only after the hills.
    std::vector<Port> joins;
    for (float fraction : {0.34f, 0.43f, 0.55f}) {
        const float z = land.foot + fraction * (land.crest - land.foot);
        joins.push_back(builder.junction(trunk, {channel.center(z), z}));
    }
    const auto east_stop = builder.junction(east_avenue, {spur.center(foot) * 0.84f, plain});
    if (builder.branch("East return", Class::collector, joins, {east_stop}) != missing) ++result.loops;
    if (western != missing) {
        const auto hill = anchors[west].target;
        joins.clear();
        for (float fraction : {0.48f, 0.68f, 0.32f})
            joins.push_back(
                builder.junction(western, Vector2Lerp(graph.edges[western].line.back().xz, hill, fraction)));
        const auto west_stop = builder.junction(avenue, {hill.x, plain});
        if (builder.branch("West return", Class::residential, joins, {west_stop}) != missing) ++result.loops;
    }
    return finish();
}
} // namespace roads

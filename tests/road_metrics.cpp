#include "road_surface.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string_view>

namespace {
using namespace roads;
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// Independent check including non-neighboring segments of the same edge.
int crossings(const Graph& graph) {
    int count = 0;
    const auto side = [](Vector2 a, Vector2 b, Vector2 p) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    };
    for (Id i = 0; i < graph.edges.size(); ++i) {
        const auto& first = graph.edges[i].line;
        for (Id j = 0; j <= i; ++j) {
            const auto& second = graph.edges[j].line;
            for (Id u = 1; u < first.size(); ++u) {
                auto a = first[u - 1].xz, b = first[u].xz;
                for (Id v = 1; v < second.size() && (i != j || v + 1 < u); ++v) {
                    auto c = second[v - 1].xz, d = second[v].xz;
                    if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
                        std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y))
                        continue;
                    const auto& e = graph.edges[i];
                    const auto& f = graph.edges[j];
                    if (i != j && ((u == 1 && ((v == 1 && e.from == f.from) ||
                                               (v + 1 == second.size() && e.from == f.to))) ||
                                   (u + 1 == first.size() && ((v == 1 && e.to == f.from) ||
                                                              (v + 1 == second.size() && e.to == f.to)))))
                        continue;
                    if (side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0) ++count;
                }
            }
        }
    }
    return count;
}

int sightlines(const terrain::Field& field, Vector2 point) {
    const auto grid = field.grid();
    const float h = field.sample(point.x, point.y).height + 1.65f;
    int clear = 0;
    for (float x = -grid.half_x(); x <= grid.half_x(); x += 10) {
        bool visible = true;
        for (int i = 1; i < 500; ++i) {
            const float t = static_cast<float>(i) / 500;
            const auto p = Vector2Lerp(point, {x, -165}, t);
            if (field.sample(p.x, p.y).height > std::lerp(h, terrain::coast.plain, t)) {
                visible = false;
                break;
            }
        }
        clear += visible;
    }
    return clear;
}

struct Grades {
    double length{}, sum{}, steep{};
    float peak{};
    std::array<double, 3> by_class{};
    std::array<float, 3> maximum{};
    std::vector<std::pair<float, double>> distribution;

    void add(const Edge& edge, double run, float grade) {
        const auto kind = static_cast<Id>(edge.kind);
        const double meters = run * std::hypot(1.0, grade);
        length += meters;
        by_class[kind] += meters;
        sum += meters * grade;
        distribution.emplace_back(grade, meters);
        if (grade > edge.design.preferred) steep += meters;
        maximum[kind] = std::max(maximum[kind], grade);
        peak = std::max(peak, grade);
    }

    double mean() const { return length > 0 ? sum / length : 0; }

    float p95() {
        std::ranges::sort(distribution);
        double total = 0;
        for (auto [grade, meters] : distribution) {
            total += meters;
            if (total >= length * 0.95) return grade;
        }
        return 0;
    }
};

// Independently walk the final triangulation in cell coordinates. The gradient
// is constant inside a triangle, even on very short pieces near a grid vertex.
void measure_surface(Grades& grades, const Edge& edge, const terrain::Field& field) {
    const auto grid = field.grid();
    std::vector<double> cuts;
    for (Id i = 1; i < edge.line.size(); ++i) {
        const auto a = edge.line[i - 1].xz, b = edge.line[i].xz;
        const double x = (static_cast<double>(a.x) + grid.half_x()) / grid.spacing;
        const double z = (static_cast<double>(a.y) + grid.half_z()) / grid.spacing;
        const double u = (static_cast<double>(b.x) + grid.half_x()) / grid.spacing;
        const double v = (static_cast<double>(b.y) + grid.half_z()) / grid.spacing;
        cuts = {0, 1};
        const auto split = [&](double lo, double hi) {
            for (double s = std::floor(std::min(lo, hi)) + 1; s < std::max(lo, hi); ++s)
                cuts.push_back((s - lo) / (hi - lo));
        };
        split(x, u);
        split(z, v);
        split(x + z, u + v);
        std::ranges::sort(cuts);
        for (Id k = 1; k < cuts.size(); ++k) {
            if (cuts[k] == cuts[k - 1]) continue;
            const double t = (cuts[k] + cuts[k - 1]) / 2;
            const double px = std::lerp(x, u, t), pz = std::lerp(z, v, t);
            const double col = std::floor(px), row = std::floor(pz);
            const double offset = px - col + pz - row <= 1 ? 0.25 : 0.75;
            const auto face = field.sample(static_cast<float>((col + offset) * grid.spacing - grid.half_x()),
                                           static_cast<float>((row + offset) * grid.spacing - grid.half_z()));
            grades.add(edge, Vector2Distance(a, b) * (cuts[k] - cuts[k - 1]),
                       std::abs(face.directional(b - a)));
        }
    }
}

bool report(terrain::Seed seed) {
    const auto begin = Clock::now();
    const auto original = terrain::generate(seed);
    const double terrain_ms = elapsed(begin);
    const auto n = roads::generate(original);
    const auto& g = n.graph;
    const auto integrated = Clock::now();
    const auto surface = integrate(original, g);
    const double integration_ms = elapsed(integrated);
    const auto terrain_start = Clock::now();
    auto sections = terrain::build_sections(surface.field);
    const double terrain_mesh_ms = elapsed(terrain_start);
    const auto mesh_start = Clock::now();
    const auto meshes = extract_roads(surface, sections);
    const double mesh_ms = elapsed(mesh_start), total_ms = elapsed(begin);

    int invalid = surface.invalid_grades;
    const int conflicts = crossings(g);
    std::size_t graph = sizeof(Network) + g.nodes.capacity() * sizeof(Node) +
                        g.edges.capacity() * sizeof(Edge) + n.links.capacity() * sizeof(Connection);
    std::size_t samples = 0, raw = 0, triangles = 0, road_bytes = 0;
    for (const auto& node : g.nodes)
        graph += node.incident.capacity() * sizeof(Id);
    for (const auto& link : n.links) {
        raw += link.raw.capacity() * sizeof(Vector2);
        if (link.failure != Failure::none)
            std::cerr << seed << " " << link.name << " - " << describe(link.failure) << '\n';
    }
    Grades grades, built;
    float min_radius = blocked, residual = 0;
    const auto terrace = terrain::coast.terraces.front();
    const Disc preserve[]{{terrace.center, terrace.radius + 5}};
    for (const auto& edge : g.edges) {
        const Request r{{edge.line.front().xz},  {edge.line.back().xz}, edge.design, preserve, {},
                        edge.kind == Class::tram};
        if (!valid_path(edge.line, original, r, {})) ++invalid;
        min_radius = std::min(min_radius, edge.min_radius);
        for (Id i = 0; i < edge.line.size(); ++i) {
            const auto p = edge.line[i];
            residual = std::max(residual, std::abs(surface.field.sample(p.xz.x, p.xz.y).height - p.height));
            if (i == 0) continue;
            const auto prev = edge.line[i - 1];
            const float run = Vector2Distance(p.xz, prev.xz);
            grades.add(edge, run, std::abs(p.height - prev.height) / run);
        }
        measure_surface(built, edge, surface.field);
        samples += edge.line.capacity() * sizeof(Point);
    }
    for (Id i = 0; i < designs.size(); ++i)
        if (built.maximum[i] > designs[i].limit) {
            std::cerr << seed << " integrated grade above limit for class " << i << '\n';
            ++invalid;
        }
    for (const auto& m : meshes) {
        const auto& s = m.surface;
        road_bytes +=
            (s.positions.size() + s.normals.size() + m.bands.size() + m.paint.size() + m.grading.size()) *
                sizeof(float) +
            s.indices.size() * sizeof(unsigned short);
        triangles += s.indices.size() / 3;
    }
    double mean = 0;
    float cut = 0, fill = 0;
    Id modified = 0;
    for (const auto& finish : surface.pavement) {
        const float delta = finish.change;
        mean += std::abs(delta);
        modified += delta != 0;
        cut = std::max(cut, -delta);
        fill = std::max(fill, delta);
    }
    const auto count = static_cast<double>(surface.pavement.size());
    Id reached = 0;
    for (Id i = 0; i < places; ++i) {
        if (g.connected(n.anchors[west_gate].node, n.anchors[i].node))
            ++reached;
        else
            std::cerr << seed << " unresolved " << names[i] << '\n';
    }
    const auto rim = terrace.center - Vector2{0, terrace.radius};
    const auto ms = n.ms;
    std::cout << seed << ',' << g.nodes.size() << ',' << g.edges.size() << ',' << g.components() << ','
              << reached << ',' << places - reached << ',' << n.loops << ',' << grades.length << ','
              << grades.by_class[0] << ',' << grades.by_class[1] << ',' << grades.by_class[2] << ','
              << g.length() << ',' << 100 * grades.mean() << ',' << 100 * grades.p95() << ','
              << 100 * grades.peak << ',' << 100 * grades.maximum[0] << ',' << 100 * grades.maximum[1] << ','
              << 100 * grades.maximum[2] << ',' << grades.steep << ','
              << (min_radius == blocked ? 0 : min_radius) << ',' << cut << ',' << fill << ',' << mean / count
              << ',' << static_cast<double>(modified) / count << ',' << conflicts << ','
              << n.geometry_failures << ',' << invalid << ',' << n.routing_failures << ',' << n.searches
              << ',' << n.expanded << ',' << n.frontier << ',' << terrain_ms << ',' << ms.anchors << ','
              << ms.routing << ',' << ms.network << ',' << ms.refinement << ',' << ms.profile << ','
              << integration_ms << ',' << mesh_ms << ',' << terrain_mesh_ms << ',' << total_ms << ','
              << triangles << ',' << graph << ',' << samples << ',' << raw << ',' << n.search_bytes << ','
              << road_bytes << ',' << residual << ',' << sightlines(original, terrace.center) << ','
              << sightlines(surface.field, terrace.center) << ',' << sightlines(original, rim) << ','
              << sightlines(surface.field, rim) << ',' << n.refinement_rejections << ',' << built.length
              << ',' << 100 * built.mean() << ',' << 100 * built.p95() << ',' << 100 * built.peak << ','
              << 100 * built.maximum[0] << ',' << 100 * built.maximum[1] << ',' << 100 * built.maximum[2]
              << ',' << built.steep << '\n';
    return reached == places && g.components() == 1 && !invalid && !conflicts;
}
} // namespace

int main(int argc, char** argv) {
    terrain::Seed first = 24, last = 55;
    const auto parse = [](std::string_view text, terrain::Seed& seed) {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, seed);
        return result.ec == std::errc{} && result.ptr == end;
    };
    if (argc != 1 && (argc != 3 || !parse(argv[1], first) || !parse(argv[2], last) || first > last)) {
        std::cerr << "Usage: road-metrics [first last]\n";
        return 2;
    }
    std::cout
        << "seed,nodes,edges,components,reached,unresolved,optional,length_m,tram_m,collector_m,residential_"
           "m,plan_m,"
           "mean_grade_pct,p95_grade_pct,max_grade_pct,tram_max_pct,collector_max_pct,residential_max_pct,"
           "above_preferred_m,"
           "min_radius_m,max_cut_m,max_fill_m,mean_abs_change_m,modified_fraction,invalid_crossings,geometry_"
           "failures,"
           "invalid_final,routing_failures,searches,expanded,frontier,terrain_ms,anchors_ms,routing_ms,"
           "network_ms,"
           "refinement_ms,profile_ms,integration_ms,road_mesh_ms,terrain_mesh_ms,total_cpu_ms,road_triangles,"
           "graph_bytes,line_bytes,raw_bytes,search_bytes,road_mesh_bytes,profile_error_m,center_before,"
           "center_after,rim_before,rim_after,refinement_rejections,surface_length_m,surface_mean_grade_pct,"
           "surface_p95_grade_pct,surface_max_grade_pct,surface_tram_max_pct,surface_collector_max_pct,"
           "surface_residential_max_pct,surface_above_preferred_m\n";
    std::cout.precision(9);
    bool success = true;
    for (auto seed = first;; ++seed) {
        if (!report(seed)) success = false;
        if (seed == last) break;
    }
    return success ? 0 : 1;
}

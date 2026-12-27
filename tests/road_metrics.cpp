#include "survey.hpp"

namespace {
using namespace survey;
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
            s.indices.size() * sizeof(unsigned short) + m.minor.size();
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
    return survey::run(
        argc, argv, "road-metrics",
        [] {
            std::cout << "seed,nodes,edges,components,reached,unresolved,optional,length_m,tram_m,collector_"
                         "m,residential_"
                         "m,plan_m,"
                         "mean_grade_pct,p95_grade_pct,max_grade_pct,tram_max_pct,collector_max_pct,"
                         "residential_max_pct,"
                         "above_preferred_m,"
                         "min_radius_m,max_cut_m,max_fill_m,mean_abs_change_m,modified_fraction,invalid_"
                         "crossings,geometry_"
                         "failures,"
                         "invalid_final,routing_failures,searches,expanded,frontier,terrain_ms,anchors_ms,"
                         "routing_ms,"
                         "network_ms,"
                         "refinement_ms,profile_ms,integration_ms,road_mesh_ms,terrain_mesh_ms,total_cpu_ms,"
                         "road_triangles,"
                         "graph_bytes,line_bytes,raw_bytes,search_bytes,road_mesh_bytes,profile_error_m,"
                         "center_before,"
                         "center_after,rim_before,rim_after,refinement_rejections,surface_length_m,surface_"
                         "mean_grade_pct,"
                         "surface_p95_grade_pct,surface_max_grade_pct,surface_tram_max_pct,surface_collector_"
                         "max_pct,"
                         "surface_residential_max_pct,surface_above_preferred_m\n";
        },
        report);
}

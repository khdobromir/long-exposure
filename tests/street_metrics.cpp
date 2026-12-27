#include "streets.hpp"
#include "survey.hpp"

#include <numeric>

namespace {
using namespace survey;
using namespace streets;

constexpr std::array classes{"tram", "collector", "residential", "local", "lane", "passage", "stair"};
constexpr std::array pairs{std::pair{overlook, lower}, std::pair{east, lower}, std::pair{west, valley},
                           std::pair{east, west}};

struct Grades {
    std::array<double, 7> lengths{}, sums{};
    std::array<float, 7> peaks{};
    void add(const Edge& edge, double run, float grade) {
        const auto i = static_cast<Id>(edge.kind);
        const double length = run * std::hypot(1., grade);
        lengths[i] += length;
        sums[i] += length * grade;
        peaks[i] = std::max(peaks[i], grade);
    }
    void write() const {
        for (Id i = 0; i < classes.size(); ++i)
            std::cout << ',' << (lengths[i] > 0 ? 100 * sums[i] / lengths[i] : 0) << ',' << 100 * peaks[i];
    }
};

void header() {
    std::cout << "seed,primary_m,local_m,lane_m,passage_m,pedestrian_m,stair_m,total_m,nodes,edges,"
                 "junctions,dead_ends,components,reached,unresolved,local_loops,local_routes,shortcuts,"
                 "stairs,flights,steps,mean_gap_m,min_gap_m,invalid_crossings,invalid_geometry,"
                 "invalid_stairs,rejected_streets,rejected_foot,mean_saved_m,median_saved_m,max_saved_m,"
                 "max_cut_m,max_fill_m,modified_fraction,suitable_fraction,center_original,center_primary,"
                 "center_full,rim_original,rim_primary,rim_full,terrain_ms,primary_ms,orientation_ms,"
                 "local_ms,analysis_ms,path_ms,stairs_ms,integration_ms,terrain_mesh_ms,road_mesh_ms,"
                 "stair_mesh_ms,total_cpu_ms,graph_bytes,orientation_bytes,index_bytes,pedestrian_bytes,"
                 "contact_bytes,stair_mesh_bytes,surface_mesh_bytes,search_bytes";
    for (auto prefix : {"", "surface_"})
        for (auto kind : classes)
            std::cout << ',' << prefix << kind << "_mean_pct," << prefix << kind << "_max_pct";
    for (auto label : {"overlook_lower", "east_lower", "west_valley", "east_west"})
        for (auto mode : {"primary", "vehicle", "walk"})
            std::cout << ',' << label << '_' << mode << "_m";
    std::cout << ",min_saved_m,min_detour_ratio,min_riser_m,max_riser_m,min_tread_m,max_tread_m\n";
}

Id bytes(const terrain::Section& mesh) {
    return (mesh.positions.size() + mesh.normals.size()) * sizeof(float) +
           mesh.indices.size() * sizeof(unsigned short);
}

bool report(terrain::Seed seed) {
    const auto start = Clock::now();
    const auto base = terrain::generate(seed);
    const auto terrain_ms = elapsed(start);
    const auto primary = roads::generate(base);
    const auto primary_ms = elapsed(start) - terrain_ms;
    const auto d = grow(base, primary.graph, seed);
    const auto& g = d.graph;
    const auto integrate_start = Clock::now();
    const auto surface = integrate(base, g, terrain::coast, {}, d.stairs);
    const auto integration_ms = elapsed(integrate_start);
    const auto mesh_start = Clock::now();
    auto sections = terrain::build_sections(surface.field);
    const auto terrain_mesh_ms = elapsed(mesh_start);
    const auto road_start = Clock::now();
    const auto meshes = extract_roads(surface, sections);
    const auto road_mesh_ms = elapsed(road_start);
    const auto stair_start = Clock::now();
    const auto steps = build_stairs(d.stairs);
    const auto stair_mesh_ms = elapsed(stair_start), total_ms = elapsed(start);
    const auto baseline = integrate(base, primary.graph);
    const auto terrace = terrain::coast.terraces.front();
    const Disc reserve{terrace.center, terrace.radius + 5};
    int invalid = surface.invalid_grades, invalid_stairs = 0, junctions = 0, dead = 0, flights = 0, count = 0;
    const auto conflicts = crossings(g);
    Id graph_bytes = sizeof(Graph) + g.nodes.capacity() * sizeof(Node) + g.edges.capacity() * sizeof(Edge);
    Id foot_bytes = d.shortcuts.capacity() * sizeof(Shortcut) + d.stairs.capacity() * sizeof(Stairway);
    Id mesh_bytes = 0;
    for (const auto& section : sections)
        mesh_bytes += bytes(section);
    for (const auto& m : meshes)
        mesh_bytes += bytes(m.surface) + m.minor.size() +
                      (m.bands.size() + m.paint.size() + m.grading.size()) * sizeof(float);
    for (const auto& node : g.nodes) {
        junctions += node.incident.size() > 2;
        dead += node.incident.size() == 1;
        graph_bytes += node.incident.capacity() * sizeof(Id);
    }
    float min_gap = blocked;
    double sum_gap = 0;
    int gaps = 0;
    Grades design, built;
    for (const auto& e : g.edges) {
        auto line_bytes = e.line.capacity() * sizeof(Point);
        graph_bytes += line_bytes;
        if (pedestrian(e.kind)) foot_bytes += line_bytes;
        const Request r{{e.line.front().xz},  {e.line.back().xz}, e.design, {&reserve, 1}, {},
                        e.kind == Class::tram};
        if (!valid_path(e.line, base, r, {}, e.kind == Class::stair ? 1.55f : 0.85f) || e.from == e.to ||
            g.nodes.at(e.from).site.xz != e.line.front().xz || g.nodes.at(e.to).site.xz != e.line.back().xz)
            ++invalid;
        for (Id i = 1; i < e.line.size(); ++i) {
            const auto a = e.line[i - 1], b = e.line[i];
            const float run = Vector2Distance(a.xz, b.xz);
            design.add(e, run, std::abs(a.height - b.height) / run);
            if (e.kind == Class::stair) {
                // The walkable deck replaces the buried triangle surface.
                float h = surface.field.ground(a.xz.x, a.xz.y);
                for (int j = 1; j <= 16; ++j) {
                    const auto p = Vector2Lerp(a.xz, b.xz, static_cast<float>(j) / 16);
                    const auto y = surface.field.ground(p.x, p.y);
                    built.add(e, run / 16, std::abs(y - h) * 16 / run);
                    h = y;
                }
            }
        }
        if (e.kind != Class::stair) measure_surface(built, e, surface.field);
        if (e.kind != Class::local && e.kind != Class::lane) continue;
        // Look across the block from each midpoint, excluding incident arms.
        float gap = blocked;
        auto mid = e.line[e.line.size() / 2].xz;
        for (const auto& other : g.edges) {
            if (pedestrian(other.kind) || other.from == e.from || other.from == e.to || other.to == e.from ||
                other.to == e.to)
                continue;
            for (auto p : other.line)
                gap = std::min(gap, Vector2Distance(mid, p.xz) - (e.design.width + other.design.width) / 2);
        }
        if (std::isfinite(gap)) {
            min_gap = std::min(min_gap, gap);
            sum_gap += gap;
            ++gaps;
        }
    }
    constexpr std::array limits{designs[0], designs[1], designs[2], local, lane, passage, stair};
    for (Id i = 0; i < limits.size(); ++i) {
        if (built.peaks[i] > limits[i].limit) {
            std::cerr << seed << " surface grade " << classes[i] << ' ' << built.peaks[i] << '\n';
            ++invalid;
        }
    }
    float min_rise = blocked, min_tread = blocked, max_rise = 0, max_tread = 0;
    for (const auto& s : d.stairs) {
        flights += s.flights;
        count += s.steps;
        const auto rise = (s.high - s.low) / static_cast<float>(s.steps);
        min_rise = std::min(min_rise, rise);
        max_rise = std::max(max_rise, rise);
        min_tread = std::min(min_tread, s.tread);
        max_tread = std::max(max_tread, s.tread);
        bool valid = s.tread >= 0.25f && s.tread <= 0.4f && rise >= 0.13f && rise <= 0.19f &&
                     s.height(s.run()) == s.high;
        for (float t = -s.pad; t <= s.run() + s.pad; t += 0.08f)
            for (float side : {-0.5f, 0.f, 0.5f}) {
                const auto p = s.at(t, side * s.width);
                valid &= surface.field.sample(p.x, p.y).height < s.height(t) &&
                         std::abs(surface.field.ground(p.x, p.y) - s.height(t)) < 0.0001f;
            }
        if (!valid) ++invalid_stairs;
    }
    std::vector<float> savings;
    // Replay the insertions on the subdivided vehicle graph. Later junctions
    // merely split vehicle edges, so the distance before each new connection
    // should agree to a centimetre.
    auto replay = g;
    for (auto& node : replay.nodes)
        std::erase_if(node.incident, [&](Id id) { return pedestrian(g.edges.at(id).kind); });
    float min_ratio = blocked;
    for (auto link : d.shortcuts) {
        const auto& edge = g.edges.at(link.edge);
        const float before = distances(replay, edge.from, true).at(edge.to);
        if (!pedestrian(edge.kind) || !std::isfinite(before) || std::abs(before - link.before) > 0.01f ||
            link.saved < 60 || link.before < 2.1f * edge.distance ||
            std::abs(link.saved - (link.before - edge.distance)) > 0.001f)
            ++invalid;
        min_ratio = std::min(min_ratio, link.before / edge.distance);
        savings.push_back(link.saved);
        replay.nodes[edge.from].incident.push_back(link.edge);
        replay.nodes[edge.to].incident.push_back(link.edge);
    }
    std::ranges::sort(savings);
    const Id n = savings.size();
    float cut = 0, fill = 0;
    double changed = 0, available = 0;
    for (const auto& p : surface.pavement) {
        cut = std::max(cut, -p.change);
        fill = std::max(fill, p.change);
        changed += std::abs(p.change) > 1e-5f;
    }
    if (cut > 2.10001f || fill > 2.10001f) ++invalid;
    for (auto c : d.field)
        available += c.depth >= 8 && c.depth < 30 && c.guide.suitability > 0.35f;
    int reached = 0;
    for (auto a : primary.anchors)
        reached += g.connected(primary.anchors[west_gate].node, a.node);
    const auto& m = design.lengths;
    std::cout << seed << ',' << m[0] + m[1] + m[2] << ',' << m[3] << ',' << m[4] << ',' << m[5] << ','
              << m[5] + m[6] << ',' << m[6] << ',' << std::accumulate(m.begin(), m.end(), 0.) << ','
              << g.nodes.size() << ',' << g.edges.size() << ',' << junctions << ',' << dead << ','
              << g.components() << ',' << reached << ',' << static_cast<int>(places) - reached << ','
              << d.loops << ',' << d.streets << ',' << n << ',' << d.stairs.size() << ',' << flights << ','
              << count << ',' << (gaps ? sum_gap / gaps : 0) << ',' << (gaps ? min_gap : 0) << ','
              << conflicts << ',' << invalid << ',' << invalid_stairs << ',' << d.rejected << ','
              << d.rejected_paths << ','
              << (n ? std::accumulate(savings.begin(), savings.end(), 0.) / static_cast<double>(n) : 0) << ','
              << (n ? 0.5f * (savings[n / 2] + savings[(n - 1) / 2]) : 0) << ',' << (n ? savings.back() : 0)
              << ',' << cut << ',' << fill << ',' << changed / static_cast<double>(surface.pavement.size())
              << ',' << available / static_cast<double>(d.field.size());
    for (Vector2 p : {terrace.center, terrace.center - Vector2{0, terrace.radius}})
        std::cout << ',' << sightlines(base, p) << ',' << sightlines(baseline.field, p) << ','
                  << sightlines(surface.field, p);
    std::cout << ',' << terrain_ms << ',' << primary_ms << ',' << d.field_ms << ',' << d.growth_ms << ','
              << d.analysis_ms << ',' << d.path_ms << ',' << d.stair_ms << ',' << integration_ms << ','
              << terrain_mesh_ms << ',' << road_mesh_ms << ',' << stair_mesh_ms << ',' << total_ms << ','
              << graph_bytes << ',' << d.field.capacity() * sizeof(Cell) << ',' << d.index_bytes << ','
              << foot_bytes << ',' << surface.field.contact_bytes() << ',' << bytes(steps) << ','
              << mesh_bytes << ',' << primary.search_bytes;
    design.write();
    built.write();
    for (auto [a, b] : pairs) {
        auto from = primary.anchors[a].node, to = primary.anchors[b].node;
        if (from == missing || to == missing)
            std::cout << ",,,";
        else
            std::cout << ',' << distances(primary.graph, from, false)[to] << ','
                      << distances(g, from, false)[to] << ',' << distances(g, from, true)[to];
    }
    std::cout << ',' << (n ? savings.front() : 0) << ',' << (n ? min_ratio : 0) << ','
              << (count ? min_rise : 0) << ',' << max_rise << ',' << (count ? min_tread : 0) << ','
              << max_tread << '\n';
    const bool success =
        reached == places && g.components() == 1 && !invalid && !conflicts && !invalid_stairs;
    if (!success)
        std::cerr << seed << " reached " << reached << " invalid " << invalid << " crossings " << conflicts
                  << " stair errors " << invalid_stairs << '\n';
    return success;
}
} // namespace

int main(int argc, char** argv) {
    return survey::run(argc, argv, "street-metrics", header, report);
}

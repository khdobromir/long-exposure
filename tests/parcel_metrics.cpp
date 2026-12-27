#include "parcel_checks.hpp"
#include "survey.hpp"
#include "exploration.hpp"

#include <numeric>
#include <set>

namespace {
using namespace parcels;
using namespace survey;
using roads::Class;

struct Distribution {
    std::vector<double> data;
    void write() {
        if (data.empty()) data.push_back(0);
        std::ranges::sort(data);
        const double count = static_cast<double>(data.size());
        std::cout << ',' << data.front() << ',' << std::accumulate(data.begin(), data.end(), 0.) / count
                  << ',' << data[(data.size() - 1) / 2] << ',' << data[(data.size() * 95 - 1) / 100] << ','
                  << data.back();
    }
};
constexpr std::array measures{"area_m2",   "frontage_m",    "depth_m",      "footprint_m2",
                              "setback_m", "level_delta_m", "wall_height_m"};
void header() {
    std::cout
        << "seed,regions,enclosed,open,unallocated_regions,tiny_regions,proposals,accepted,rejected,"
           "space,occupied,access,relief,gap,bend,shop,mixed,house,hillside,west,east,lower,tram,lane,"
           "passage,landing,"
           "west_m2,east_m2,lower_m2,west_foot_m2,east_foot_m2,lower_foot_m2,"
           "pedestrian_only,vehicle,corners,gardens,area_m2,envelope_m2,footprint_m2,private_unbuilt_m2,"
           "circulation_m2,buffer_m2,reserve_m2,steep_m2,open_m2,residual_m2,"
           "footprint_fraction,frontage_fraction,platforms,cut_m3,fill_m3,max_change_m,wall_m,level,"
           "ramp,access_stairs,access_steps";
    for (auto label : measures)
        for (auto stat : {"min", "mean", "median", "p95", "max"})
            std::cout << ',' << label << '_' << stat;
    std::cout
        << ",invalid_boundaries,invalid_footprints,overlaps,footprint_overlaps,encroachments,missing_"
           "frontage,"
           "inaccessible,invalid_walls,surface_errors,grade_errors,stair_errors,unresolved,components,"
           "nonfinite,coverage_error_m2,"
           "center_streets,center_terraces,center_proxies,rim_streets,rim_terraces,rim_proxies,alternate_rim,"
           "streets_ms,land_ms,subdivision_ms,eligibility_ms,terrace_ms,access_ms,surface_ms,street_mesh_ms,"
           "parcel_mesh_ms,total_cpu_ms,plan_bytes,temporary_bytes,mesh_bytes,vertices,triangles,preview_"
           "triangles\n";
}

// Independent double precision projection intervals, including both windings.
bool intersects(const Quad& a, const Quad& b) {
    for (auto& q : {a, b})
        for (Id i = 0; i < 4; i++) {
            auto v = q[(i + 1) % 4] - q[i];
            const auto range = [&](const Quad& polygon) {
                double lo = 1e10, hi = -1e10;
                for (auto p : polygon) {
                    const double t = double(v.x) * p.y - double(v.y) * p.x;
                    lo = std::min(lo, t);
                    hi = std::max(hi, t);
                }
                return std::pair{lo, hi};
            };
            auto [l, r] = range(a);
            auto [u, w] = range(b);
            if (std::min(r, w) - std::max(l, u) <= .00011 * std::hypot(v.x, v.y)) return false;
        }
    return true;
}

float distance(Vector2 p, Vector2 a, Vector2 b) {
    auto d = b - a;
    return Vector2Distance(p,
                           a + d * std::clamp(Vector2DotProduct(p - a, d) / Vector2LengthSqr(d), 0.f, 1.f));
}

struct Audit {
    int boundaries{}, footprints{}, overlap{}, foot_overlap{}, encroachment{}, frontage{}, access{}, walls{},
        surface{}, grades{}, stairs{}, nonfinite{};
    std::set<std::uint64_t> ids;
    void add(const roads::Edge& edge, double, float grade) { grades += grade > edge.design.limit; }
    void inspect(const Site& s, const Plan& plan, const terrain::Field& field, const roads::Graph& graph) {
        const auto q = s.shape();
        if (area(q) < 30 || std::abs(area(q) - s.width * s.depth) > .003 || s.region < 1 ||
            !ids.insert(s.id).second)
            ++boundaries;
        for (Id i = 0; i < 4; i++) {
            const auto v = q[(i + 1) % 4] - q[i], u = q[(i + 2) % 4] - q[i];
            if (!(v.x * u.y > v.y * u.x)) ++boundaries;
        }
        if (!std::isfinite(s.peak + s.level + s.cut + s.fill + s.gate.height + area(q) + area(s.footprint)))
            ++nonfinite;
        if (area(s.footprint) < 12 || area(s.envelope) + .001 < area(s.footprint)) ++footprints;
        for (auto p : s.footprint) {
            const auto u = s.local(p);
            if (std::abs(u.x) > s.width / 2 - .55f || u.y < Site::strip + s.gate.run + .4f ||
                u.y > s.rear(u.x) - .7f || std::abs(field.ground(p.x, p.y) - s.level) > .0001f)
                ++footprints;
        }
        if (s.garden &&
            (!(area(*s.garden) > 3) || intersects(*s.garden, q) || plan.map.region(*s.garden) != s.region))
            ++boundaries;
        // Check the full parcel and garden against the mask with independent projections.
        const auto check_land = [&](const Quad& shape) {
            auto grid = plan.map.grid;
            const Bounds box(shape);
            if (!grid.contains(box.low.x, box.low.y) || !grid.contains(box.high.x, box.high.y)) {
                ++boundaries;
                return;
            }
            for (int z = static_cast<int>(box.low.y + grid.half_z());
                 static_cast<float>(z) < box.high.y + grid.half_z(); ++z)
                for (int x = static_cast<int>(box.low.x + grid.half_x());
                     static_cast<float>(x) < box.high.x + grid.half_x(); ++x) {
                    const auto& cell = plan.map.at(x, z);
                    if (cell.kind == Land::free && cell.region == s.region) continue;
                    const Vector2 a{static_cast<float>(x) - grid.half_x(),
                                    static_cast<float>(z) - grid.half_z()};
                    if (intersects(shape, {a, a + Vector2{1, 0}, a + Vector2{1, 1}, a + Vector2{0, 1}}))
                        ++encroachment;
                }
        };
        check_land(q);
        if (s.garden) check_land(*s.garden);
        const auto bounds = Bounds(q);
        for (const auto& other : plan.sites) {
            if (&other == &s) break;
            if (Vector2DistanceSqr(s.origin, other.origin) > 3600) continue;
            overlap += intersects(q, other.shape());
            if (s.garden) {
                overlap += intersects(*s.garden, other.shape()) ||
                           (other.garden && intersects(*s.garden, *other.garden));
                access += intersects(*s.garden, other.approach());
            }
            if (other.garden) {
                overlap += intersects(*other.garden, q);
                access += intersects(*other.garden, s.approach());
            }
            foot_overlap += intersects(s.footprint, other.footprint);
            if (intersects(q, other.approach()) || intersects(s.approach(), other.shape()) ||
                intersects(s.approach(), other.approach()))
                ++access;
        }
        const auto gate = s.at(s.gate.x, -s.clearance);
        float nearest = roads::blocked;
        const auto& route = graph.edges.at(s.edge);
        for (const auto& e : graph.edges) {
            float radius = e.design.width / 2;
            for (Id i = 1; i < e.line.size(); ++i) {
                auto a = e.line[i - 1].xz, b = e.line[i].xz;
                if (&route == &e) nearest = std::min(nearest, distance(gate, a, b));
                if (std::max(a.x, b.x) + radius < bounds.low.x ||
                    std::min(a.x, b.x) - radius > bounds.high.x ||
                    std::max(a.y, b.y) + radius < bounds.low.y || std::min(a.y, b.y) - radius > bounds.high.y)
                    continue;
                for (Id k = 0; k < 4; k++) {
                    auto c = q[k], d = q[(k + 1) % 4];
                    if (std::min({distance(c, a, b), distance(a, c, d), distance(b, c, d)}) < radius + .35f)
                        ++encroachment;
                }
            }
        }
        if (nearest > route.design.width / 2 || s.station < s.width / 2 - .01f ||
            s.station + s.width / 2 > route.length + .01f || s.width < 5 || s.side == 0)
            ++frontage;
        Observer walker(field, {{gate.x, 0, gate.y}, std::atan2(s.inward.x, -s.inward.y) * RAD2DEG});
        const float end = s.local(s.footprint.front()).y;
        auto local = [&]() {
            auto p = walker.view().position;
            return s.local({p.x, p.z});
        };
        float previous = walker.view().position.y;
        for (int i = 0; i < 140 && local().y < end; i++) {
            walker.update({.forward = true}, .05f, true, {}, &field);
            float h = walker.view().position.y;
            if (std::abs(h - previous) > .09f) ++surface;
            previous = h;
        }
        if (local().y < end || std::abs(local().x - s.gate.x) > .05f ||
            std::abs(previous - s.level - tuning::eye) > .001f || s.gate.width < 1.09f ||
            (s.vehicle && (streets::pedestrian(route.kind) || route.kind == Class::tram)))
            ++access;
        const auto rise = std::abs(s.level - s.gate.height);
        const float steps = static_cast<float>(s.gate.steps);
        if (!(s.gate.run > 0) || steps < 0) ++access;
        if (steps > 0) {
            if (s.vehicle || rise > .18001f * steps || s.gate.run < .31f * steps) ++access;
        } else if (rise > (s.vehicle ? .125f : .21f) * s.gate.run + .00001f)
            ++access;
        for (int i = 0; i < 140 && local().y > -s.clearance; ++i) {
            walker.update({.back = true}, .05f, true, {}, &field);
            const float h = walker.view().position.y;
            if (std::abs(h - previous) > .09f) ++surface;
            previous = h;
        }
        if (local().y > -s.clearance || std::abs(local().x - s.gate.x) > .05f) ++access;
        for (Id i = s.first_wall; i < s.first_wall + s.wall_count; ++i) {
            const auto& w = plan.walls.at(i);
            if (!std::isfinite(w.exposure()) || w.exposure() > 2.551f ||
                (w.inside_a - w.outside_a) * (w.inside_b - w.outside_b) < -.00001f)
                ++walls;
            for (Id j = s.first_wall; j < i; j++) {
                const auto& v = plan.walls[j];
                if (Vector2Distance(w.a, w.b) > .001f &&
                    ((v.a == w.a && v.b == w.b) || (v.a == w.b && v.b == w.a)))
                    ++walls;
            }
        }
    }
};

int previews(const terrain::Field& field, Vector2 origin) {
    const auto& plan = *field.development();
    auto eye = field.ground(origin.x, origin.y) + tuning::eye;
    int clear = 0;
    for (int x = -200; x <= 200; x += 10) {
        bool visible = true;
        for (int i = 1; i < 500; i++) {
            float t = static_cast<float>(i) / 500;
            const auto p = Vector2Lerp(origin, {static_cast<float>(x), -165}, t);
            float h = field.ground(p.x, p.y);
            if (auto s = plan.platform(p)) {
                const auto v = s->local(p);
                const auto a = s->local(s->footprint[0]), b = s->local(s->footprint[2]);
                if (v.x >= a.x && v.x <= b.x && v.y >= a.y && v.y <= b.y) h += preview_height(*s);
            }
            if (h > std::lerp(eye, terrain::coast.plain, t)) {
                visible = false;
                break;
            }
        }
        clear += visible;
    }
    return clear;
}

bool report(terrain::Seed seed) {
    const auto start = Clock::now();
    auto base = terrain::generate(seed);
    auto primary = roads::generate(base);
    auto d = streets::grow(base, primary.graph, seed);
    auto& g = d.graph;
    auto surface = roads::integrate(base, g, terrain::coast, {}, d.stairs);
    auto& field = surface.field;
    auto streets_ms = elapsed(start);
    auto before = Clock::now();
    auto terrain = terrain::build_sections(field);
    auto road = roads::extract_roads(surface, terrain);
    auto deck = streets::build_stairs(d.stairs);
    auto street_mesh_ms = elapsed(before);
    auto next = develop(field, d, seed);
    before = Clock::now();
    auto mesh = build_meshes(next, terrain, road);
    auto baseline = field;
    field.develop(std::move(next));
    auto mesh_ms = elapsed(before), total = elapsed(start);
    const auto& p = *field.development();
    const auto center = terrain::coast.terraces.front().center;
    const auto rim = center - Vector2{0, 6};

    Coverage cov;
    for (auto& t : terrain)
        cov.add(t);
    for (auto& t : road) {
        cov.add(t.surface);
        cov.bytes += t.minor.size() + 4 * (t.grading.size() + t.paint.size() + t.bands.size());
    }
    for (auto& t : mesh.terraces) {
        cov.add(t.surface);
        cov.bytes += 4 * t.material.size();
    }
    cov.add(deck, false);
    const auto triangles = cov.triangles;
    for (auto& t : mesh.proxies) {
        cov.add(t.surface, false);
        cov.bytes += 4 * t.material.size();
    }
    Audit audit;
    audit.grades = surface.invalid_grades;
    for (auto& e : g.edges) {
        if (e.kind != Class::stair) measure_surface(audit, e, field);
        for (auto r : e.line)
            if (field.ground(r.xz.x, r.xz.y) != baseline.ground(r.xz.x, r.xz.y)) ++audit.surface;
    }
    for (auto& s : d.stairs)
        for (float t = -s.pad; t <= s.run() + s.pad; t += .08f)
            for (float side : {-.5f, 0.f, .5f}) {
                const auto q = s.at(t, side * s.width);
                if (field.sample(q.x, q.y).height >= s.height(t) ||
                    std::abs(field.ground(q.x, q.y) - s.height(t)) > .0001f)
                    ++audit.stairs;
            }
    std::array<int, 6> rejected{};
    std::array<int, 7> land{};
    std::array<int, 4> use{};
    std::array<int, 3> count{};
    std::array<double, 3> land_area{}, foundation{};
    int gardens = 0, open = 0, empty = 0, tiny = 0, tram = 0, lane = 0, passage = 0, landing = 0, car = 0,
        corners = 0, stairs = 0, level = 0, steps = 0;
    double parcels = 0, envelopes = 0, foot = 0, frontage = 0, cut = 0, fill = 0, wall = 0;
    float peak = 0;
    std::array<Distribution, measures.size()> distributions;
    for (auto r : p.rejected)
        ++rejected[static_cast<Id>(r.reason)];
    for (auto c : p.map.cells)
        ++land[static_cast<Id>(c.kind)];
    for (auto r : p.map.regions) {
        open += r.open;
        empty += !r.sites;
        tiny += r.cells < 35;
    }
    for (const auto& s : p.sites) {
        audit.inspect(s, p, field, g);
        auto kind = g.edges[s.edge].kind;
        ++use[static_cast<Id>(s.use)];
        const Id index = s.origin.y < -125 ? 2 : s.origin.x < 0 ? 0 : 1;
        ++count[index];
        gardens += s.garden.has_value();
        const double site_area = area(s.shape()) + (s.garden ? area(*s.garden) : 0.);
        land_area[index] += site_area;
        foundation[index] += area(s.footprint);
        tram += kind == Class::tram;
        lane += kind == Class::lane;
        passage += kind == Class::passage;
        landing += s.landing;
        car += s.vehicle;
        corners += s.secondary != roads::missing;
        parcels += site_area;
        envelopes += area(s.envelope);
        foot += area(s.footprint);
        frontage += s.width;
        cut += s.cut;
        fill += s.fill;
        peak = std::max(peak, s.peak);
        stairs += s.gate.steps > 0;
        steps += s.gate.steps;
        const float change = std::abs(s.level - s.gate.height);
        level += change < .01f;
        distributions[0].data.push_back(site_area);
        distributions[1].data.push_back(s.width);
        distributions[2].data.push_back(s.depth);
        distributions[3].data.push_back(area(s.footprint));
        distributions[4].data.push_back(s.local(s.footprint[0]).y);
        distributions[5].data.push_back(change);
    }
    for (auto w : p.walls)
        if (w.exposure() > .16f) {
            wall += Vector2Distance(w.a, w.b);
            distributions[6].data.push_back(w.exposure());
        }

    const auto n = static_cast<int>(p.sites.size());
    const auto regions = static_cast<int>(p.map.regions.size());
    Id bytes = sizeof(Plan) + p.map.cells.capacity() * sizeof(parcels::Cell) +
               p.map.regions.capacity() * sizeof(Region) + p.sites.capacity() * sizeof(Site) +
               p.walls.capacity() * sizeof(Wall) + p.rejected.capacity() * sizeof(Rejection) +
               p.bins.capacity() * sizeof(std::vector<Id>);
    for (auto& bin : p.bins)
        bytes += bin.capacity() * sizeof(Id);
    const auto error = std::abs(cov.area - 160000);
    audit.surface += cov.invalid + (error > .1);
    std::cout << seed << ',' << regions << ',' << regions - open << ',' << open << ',' << empty << ',' << tiny
              << ',' << p.sites.size() + p.rejected.size() << ',' << n << ',' << p.rejected.size();
    auto write = [](auto... items) { ((std::cout << ',' << items), ...); };
    for (auto i : rejected)
        write(i);
    for (auto i : use)
        write(i);
    for (auto i : count)
        write(i);
    write(tram, lane, passage, landing);
    for (auto a : land_area)
        write(a);
    for (auto a : foundation)
        write(a);
    write(n - car, car, corners, gardens, parcels, envelopes, foot, parcels - foot, land[1], land[2],
          land[3] + land[4], land[5], land[6], land[0] - parcels, foot / 160000, frontage / (2 * g.length()),
          n, cut, fill, peak, wall, level, n - level - stairs, stairs, steps);
    for (auto& dist : distributions)
        dist.write();
    write(audit.boundaries, audit.footprints, audit.overlap, audit.foot_overlap, audit.encroachment,
          audit.frontage, audit.access, audit.walls, audit.surface, audit.grades, audit.stairs,
          primary.unresolved(), g.components(), audit.nonfinite, error);
    for (auto origin : {center, rim})
        write(sightlines(baseline, origin), sightlines(field, origin), previews(field, origin));
    write(sightlines(field, rim + Vector2{4, 0}));
    write(streets_ms, p.land_ms, p.subdivision_ms, p.eligibility_ms, p.terrace_ms, p.access_ms, p.surface_ms,
          street_mesh_ms, mesh_ms, total, bytes,
          cov.bytes + mesh.mask.size() * sizeof(Color) + surface.pavement.size() * sizeof(Pavement),
          cov.bytes, cov.vertices, cov.triangles, cov.triangles - triangles);
    std::cout << '\n';
    bool ok = n > 0 && g.components() == 1 && !primary.unresolved() &&
              !(audit.boundaries || audit.footprints || audit.overlap || audit.foot_overlap ||
                audit.encroachment || audit.frontage || audit.access || audit.walls || audit.surface ||
                audit.grades || audit.stairs || audit.nonfinite);
    if (!ok) std::cerr << "Invalid district " << seed << '\n';
    return ok;
}
} // namespace
int main(int argc, char** argv) {
    return survey::run(argc, argv, "parcel-metrics", header, report);
}

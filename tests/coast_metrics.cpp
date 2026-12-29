#include "vegetation_checks.hpp"
#include "building_checks.hpp"
#include "coast_checks.hpp"
#include "survey.hpp"

namespace {
using namespace survey;
struct Openings {
    int water{}, shore{};
};

Openings openings(const terrain::Field& field, const std::vector<Shell>& shells, Vector2 start) {
    const Vector3 eye{start.x, field.ground(start.x, start.y) + tuning::eye, start.y};
    const auto clear = [&](Vector3 target) {
        const auto d = target - eye;
        const Ray ray{eye, Vector3Normalize(d)};
        for (int i = 1; i < 1100; i++) {
            const auto p = eye + d * (static_cast<float>(i) / 1100);
            if (p.z < coast::quay(p.x)) break;
            if (field.ground(p.x, p.z) > p.y || (p.z < coast::quay(p.x) + coast::coping && p.y < 2.2f))
                return false;
        }
        for (const auto& shell : shells) {
            if (!GetRayCollisionBox(ray, shell.bounds).hit) continue;
            for (auto& t : shell.triangles)
                if (GetRayCollisionTriangle(ray, t.a, t.b, t.c).hit) return false;
        }
        auto distance = Vector3Length(d);
        return !planting_hit(field, ray, distance);
    };
    Openings count;
    for (float x = -200; x <= 200; x += 10) {
        count.water += clear({x, 0, -420});
        count.shore += clear({x, 32, -630});
    }
    return count;
}

// Intersect the actual regional mesh edges with vertical viewing planes
// through the lookout. Each distance band must rise above the earlier ones.
struct Horizon {
    static constexpr int bins = 41;
    struct Slice {
        float near{-1}, middle{-1}, far{-1};
        bool water = true;
    };
    std::array<Slice, bins> slices;
    float channel = 10000;
    void scan(const coast::Region& region, float eye) {
        const auto from = region.lookout;
        for (auto& land : region.land) {
            for (Id i = 0; i < land.indices.size(); i += 3)
                for (Id j = 0; j < 3; j++) {
                    auto a = position(land, land.indices[i + j]),
                         b = position(land, land.indices[i + (j + 1) % 3]);
                    if (a.z > -495 || b.z > -495) continue;
                    if (a.x == 0 && b.x == 0 && (a.y >= 0) != (b.y >= 0)) {
                        const auto z = std::lerp(a.z, b.z, a.y / (a.y - b.y));
                        channel = std::min(channel, coast::quay(0) - z);
                    }
                    const auto slope = [&](Vector3 p) { return (p.x - from.x) / (from.y - p.z); };
                    if (slope(a) > slope(b)) std::swap(a, b);
                    const auto first = std::max(0, static_cast<int>(std::ceil(20 + 20 * slope(a))));
                    const auto last = std::min(bins - 1, static_cast<int>(std::floor(20 + 20 * slope(b))));
                    for (int k = first; k <= last; k++) {
                        const float u = static_cast<float>(k - 20) / 20;
                        const float den = b.x - a.x + u * (b.z - a.z);
                        if (std::abs(den) < 1e-5f) continue;
                        const auto p = Vector3Lerp(a, b, (from.x - a.x + u * (from.y - a.z)) / den);
                        if (p.y < 0) continue;
                        auto& s = slices[static_cast<Id>(k)];
                        if (p.z >= -1300) s.water = false;
                        auto& band = p.z >= -1450 ? s.near : p.z >= -2900 ? s.middle : s.far;
                        band = std::max(band, (p.y - eye) / (from.y - p.z));
                    }
                }
        }
    }
};

bool report(terrain::Seed seed) {
    const auto start = Clock::now();
    const auto raw = terrain::generate(seed);
    const auto network = roads::generate(raw);
    const auto d = streets::grow(raw, network.graph, seed);
    auto surface = roads::integrate(raw, d.graph, terrain::coast, {}, d.stairs);
    auto& field = surface.field;
    auto terrain = terrain::build_sections(field);
    auto roads = roads::extract_roads(surface, terrain);
    auto stairs = streets::build_stairs(d.stairs);
    auto next = parcels::develop(field, d, seed);
    auto meshes = parcels::build_meshes(next, terrain, roads);
    field.develop(std::move(next));
    field.build(d, seed);
    const auto& layout = *field.architecture();
    const auto& plan = *field.development();
    auto boundaries = buildings::build_boundaries(layout);
    auto utilities = buildings::build_utilities(layout, plan);
    buildings::shade_pads(meshes.mask, plan, layout);
    std::vector<buildings::Batch> architecture, massing;
    for (Id i = 0; i < plan.sites.size(); i++) {
        buildings::append(architecture, plan.sites[i], layout.lots.at(i));
        buildings::append(massing, plan.sites[i], layout.lots.at(i), false);
    }
    const auto before = Clock::now();
    const auto region = coast::generate(field, seed);
    const double regional = elapsed(before), total = elapsed(start);
    field.show_coast(true);

    CoastAudit audit;
    audit.check(field, region);
    BuildingAudit built;
    std::vector<Shell> shells;
    for (Id i = 0; i < plan.sites.size(); i++) {
        const auto& s = plan.sites[i];
        const auto& b = layout.lots[i];
        built.site(field, i);
        if (b.view_gap) continue;
        const parcels::Bounds bounds(extent(b).corners(s));
        shells.push_back(
            {{{bounds.low.x, s.level, bounds.low.y}, {bounds.high.x, s.level + b.height(), bounds.high.y}},
             built.triangles(s, b)});
    }
    const auto occupied = shells.size();
    append_boundaries(shells, boundaries, meshes, utilities, layout.utilities);
    const auto lookout = region.lookout;
    const auto center = terrain::coast.terraces.front().center;
    const auto delta = lookout - center;
    Observer walker(field, {{center.x, 0, center.y}, std::atan2(delta.x, -delta.y) * RAD2DEG});
    for (int i = 0; i < static_cast<int>(Vector2Length(delta) * 5); i++)
        walker.update({.forward = true}, .1f, true, {}, &field);
    const auto pose = walker.view().position;
    if (Vector2Distance({pose.x, pose.z}, lookout) > .3f) ++audit.blocked;
    const auto rim = center - Vector2{0, 6};
    auto descent = rim, landing = rim;
    if (!d.stairs.empty()) {
        const auto& stair = *std::ranges::max_element(d.stairs, {}, &streets::Stairway::run);
        descent = stair.at(stair.run() + 1);
        landing = stair.at(stair.run() * .45f);
    }
    Horizon horizon;
    horizon.scan(region, field.ground(lookout.x, lookout.y) + tuning::eye);
    int layers = 0, passage = 0;
    for (auto s : horizon.slices) {
        layers += (s.near > -1 && std::max(s.middle, s.far) > s.near) ||
                  (s.middle > -1 && s.far > std::max(s.middle, s.near));
        passage += s.water;
    }
    const int routes = network.unresolved() + surface.invalid_grades + (d.graph.components() != 1);
    std::cout << seed << ',' << plan.sites.size() << ',' << occupied << ',' << layout.gaps << ','
              << d.stairs.size() << ',' << routes << ',' << !built.good() << ',' << audit.invalid << ','
              << audit.seams << ',' << audit.flooded << ',' << audit.blocked << ',' << audit.port_grade << ','
              << region.approaches.x << ',' << region.approaches.y << ',' << horizon.channel << ','
              << lookout.x << ',' << lookout.y << ',' << passage << ',' << layers;
    for (auto p : {center, rim, lookout, descent, landing, Vector2{120, -210}}) {
        const auto open = openings(field, shells, p);
        std::cout << ',' << open.water << ',' << open.shore;
    }
    std::cout << ',' << audit.triangles << ',' << audit.bytes << ',' << regional << ',' << total << '\n';
    const bool good = passage > 0 && layers > 0 && audit.good() && built.good() && !routes &&
                      horizon.channel > 250 && horizon.channel < 700;
    if (!good) std::cerr << "Check coastal seed " << seed << '\n';
    return good;
}
void header() {
    std::cout << "seed,sites,built,gaps,stairs,route_flags,building_flags,invalid,seams,flooded,blocked,"
                 "port_grade,path1_x,path2_x,channel_m,lookout_x,lookout_z,passages,layers";
    for (auto v : {"center", "rim", "lookout", "descent", "landing", "basin"})
        std::cout << ',' << v << "_water," << v << "_shore";
    std::cout << ",added_triangles,added_bytes,regional_ms,total_cpu_ms\n";
}
} // namespace
int main(int argc, char** argv) { return survey::run(argc, argv, "coast-metrics", header, report); }

#include "vegetation_checks.hpp"
#include "building_checks.hpp"
#include "survey.hpp"

#include <numeric>

namespace {
using namespace survey;
struct ViewCount {
    int terraces{}, preview{}, built{}, skyline{}, sky{}, near{}, layers{}, partial{};
    void write() const {
        for (auto n : {terraces, preview, built, skyline, sky, near, layers, partial}) std::cout << ',' << n;
    }
};

// First hits along a vertical fan. Sample terrain as in the parcel survey,
// but intersect the actual shell triangles, including the roof undersides.
ViewCount visibility(const terrain::Field& field, const std::vector<Shell>& shells, Vector2 from) {
    const auto& plan = *field.development();
    const float eye = field.ground(from.x, from.y) + tuning::eye;
    ViewCount count;
    for (int k = -20; k <= 20; k++) {
        const Vector2 target{10.f * static_cast<float>(k), -165};
        const float span = Vector2Distance(from, target);
        const float low = terrain::coast.plain;
        bool terrace = true, preview = true;
        const auto cast = [&](float height, bool compare = false) {
            const auto delta = Vector3{target.x - from.x, height - eye, target.y - from.y};
            const Ray ray{{from.x, eye, from.y}, Vector3Normalize(delta)};
            float distance = Vector3Length(delta);
            bool clear = true;
            Id roof = roads::missing;
            for (int j = 1; j < 500; j++) {
                const float t = static_cast<float>(j) / 500;
                auto p = Vector2Lerp(from, target, t);
                float y = std::lerp(eye, height, t);
                if (field.ground(p.x, p.y) > y) {
                    clear = false;
                    distance *= t;
                    if (compare) terrace = preview = false;
                    break;
                }
                if (compare && preview) {
                    if (auto site = plan.platform(p)) {
                        auto q = site->local(p), a = site->local(site->footprint[0]),
                             b = site->local(site->footprint[2]);
                        if (q.x >= a.x && q.x <= b.x && q.y >= a.y && q.y <= b.y &&
                            site->level + parcels::preview_height(*site) > y)
                            preview = false;
                    }
                }
            }
            for (Id i = 0; i < shells.size(); i++) {
                if (!GetRayCollisionBox(ray, shells[i].bounds).hit) continue;
                for (const auto& tri : shells[i].triangles) {
                    auto h = GetRayCollisionTriangle(ray, tri.a, tri.b, tri.c);
                    if (!h.hit || h.distance >= distance) continue;
                    distance = h.distance;
                    roof = tri.roof ? i : roads::missing;
                    clear = false;
                }
            }
            if (planting_hit(field, ray, distance)) {
                roof = roads::missing;
                clear = false;
            }
            if (compare && distance < 15 && terrace) ++count.near;
            return std::pair{clear, roof};
        };
        auto [open, first] = cast(low, true);
        count.terraces += terrace;
        count.preview += preview;
        count.built += open;
        const auto elevated = cast(low + 18);
        count.skyline += elevated.first;
        count.partial += !open && elevated.first;
        count.sky += cast(eye + .27f * span).first;
        std::array<Id, 8> roofs{};
        int layers = 0;
        const auto record = [&](Id id) {
            if (id != roads::missing &&
                std::ranges::find(roofs.begin(), roofs.begin() + layers, id) == roofs.begin() + layers)
                roofs[static_cast<Id>(layers++)] = id;
        };
        record(first);
        record(elevated.second);
        for (float slope : {.022f, .05f, .09f, .16f, .28f, .48f}) record(cast(low - span * slope).second);
        count.layers += layers >= 2;
    }
    return count;
}

void header() {
    std::cout
        << "seed,sites,built,view_gaps,west,east,lower,old_house,detached,hillside,shop,commercial,apartment,"
           "floor1,floor2,floor3,floor4,floor5,floor6,flat,gable,hip,shed,footprint_m2,site_coverage,"
           "frontage_fraction,"
           "tram_frontage_fraction,height_min,height_mean,height_p95,height_max,invalid,unsupported,overlaps,"
           "inaccessible,circulation,vertices,triangles,batches,mesh_bytes,layout_bytes,architecture_ms,"
           "total_cpu_ms";
    for (auto view : {"centre", "rim", "descent", "landing"})
        for (auto metric : {"terraces", "preview", "built", "skyline", "sky", "near", "layers", "partial"})
            std::cout << ',' << view << '_' << metric;
    std::cout << '\n';
}

bool report(terrain::Seed seed) {
    const auto start = Clock::now();
    auto raw = terrain::generate(seed);
    auto network = roads::generate(raw);
    auto d = streets::grow(raw, network.graph, seed);
    auto surface = roads::integrate(raw, d.graph, terrain::coast, {}, d.stairs);
    auto& field = surface.field;
    auto terrain = terrain::build_sections(field);
    auto roads = roads::extract_roads(surface, terrain);
    auto stairs = streets::build_stairs(d.stairs);
    auto next = parcels::develop(field, d, seed);
    auto meshes = parcels::build_meshes(next, terrain, roads);
    field.develop(std::move(next));
    const auto before = Clock::now();
    field.build(d, seed);
    const auto& layout = *field.architecture();
    const auto& plan = *field.development();
    auto boundaries = buildings::build_boundaries(layout);
    auto utilities = buildings::build_utilities(layout, plan);
    buildings::shade_pads(meshes.mask, plan, layout);
    std::vector<buildings::Batch> batches, massing;
    for (Id i = 0; i < plan.sites.size(); i++) {
        buildings::append(batches, plan.sites[i], layout.lots.at(i));
        buildings::append(massing, plan.sites[i], layout.lots.at(i), false);
    }
    const double architecture = elapsed(before), total = elapsed(start);
    BuildingAudit audit;
    audit.circulation = surface.invalid_grades + network.unresolved() + (d.graph.components() != 1);
    std::array<int, 3> place{};
    std::array<int, 6> family{}, floors{};
    std::array<int, 4> roof{};
    std::vector<float> heights;
    std::vector<Shell> shells;
    double footprint = 0, frontage = 0, sites = 0, tram = 0, avenue = 0;
    for (const auto& e : d.graph.edges)
        if (e.kind == roads::Class::tram) avenue += e.length;
    for (Id i = 0; i < plan.sites.size(); ++i) {
        const auto& s = plan.sites[i];
        const auto& b = layout.lots[i];
        sites += area(s.shape()) + (s.garden ? area(*s.garden) : 0);
        audit.site(field, i);
        if (b.view_gap) continue;
        const parcels::Bounds bounds(extent(b).corners(s));
        shells.push_back(
            {{{bounds.low.x, s.level, bounds.low.y}, {bounds.high.x, s.level + b.height(), bounds.high.y}},
             audit.triangles(s, b)});
        ++place[s.origin.y < -125 ? 2 : s.origin.x < 0 ? 0 : 1];
        ++family.at(static_cast<Id>(b.family));
        ++floors.at(static_cast<Id>(b.floors - 1));
        ++roof.at(static_cast<Id>(b.roof));
        heights.push_back(b.height());
        footprint += area(b.base.corners(s));
        frontage += b.base.width();
        if (d.graph.edges[s.edge].kind == roads::Class::tram) tram += b.base.width();
    }
    append_boundaries(shells, boundaries, meshes, utilities, layout.utilities);
    for (auto& batch : utilities.hardware) batches.push_back(std::move(batch));
    for (auto& batch : utilities.wires) batches.push_back(std::move(batch));
    const auto parts = batches.size() + boundaries.size();
    for (auto& batch : boundaries) batches.push_back(std::move(batch));
    Id bytes = sizeof(layout) + layout.lots.capacity() * sizeof(Building) +
               layout.boundaries.capacity() * sizeof(buildings::Boundary) +
               layout.bins.capacity() * sizeof(std::vector<Id>);
    for (const auto& bin : layout.bins) bytes += bin.capacity() * sizeof(Id);
    bytes += layout.utilities.supports.capacity() * sizeof(infrastructure::Support) +
             layout.utilities.spans.capacity() * sizeof(infrastructure::Span) +
             layout.utilities.bins.capacity() * sizeof(std::vector<Id>);
    for (const auto& bin : layout.utilities.bins) bytes += bin.capacity() * sizeof(Id);
    if (heights.empty() || avenue == 0 || d.stairs.empty()) return false;
    std::ranges::sort(heights);
    Id vertices = 0, triangles = 0;
    for (auto& batch : batches) {
        const auto& mesh = batch.surface;
        const auto size = mesh.positions.size() / 3;
        vertices += size;
        triangles += mesh.indices.size() / 3;
        if (size > 65536 || batch.colors.size() != size || batch.uv.size() != 2 * size ||
            !std::ranges::all_of(batch.uv, [](float x) { return std::isfinite(x); }) ||
            std::ranges::any_of(mesh.indices, [&](Id v) { return v >= size; }))
            ++audit.invalid;
    }
    std::cout << seed << ',' << plan.sites.size() << ',' << heights.size() << ',' << layout.gaps;
    const auto counts = [](const auto& data) {
        for (int n : data) std::cout << ',' << n;
    };
    counts(place);
    counts(family);
    counts(floors);
    counts(roof);
    std::cout << ',' << footprint << ',' << footprint / sites << ',' << frontage / (2 * d.graph.length())
              << ',' << tram / (2 * avenue) << ',' << heights.front() << ','
              << std::accumulate(heights.begin(), heights.end(), 0.) / static_cast<double>(heights.size())
              << ',' << heights[(heights.size() * 95 - 1) / 100] << ',' << heights.back() << ','
              << audit.invalid << ',' << audit.unsupported << ',' << audit.overlaps << ','
              << audit.inaccessible << ',' << audit.circulation << ',' << vertices << ',' << triangles << ','
              << parts << ','
              << vertices * (8 * sizeof(float) + sizeof(Color)) + triangles * 3 * sizeof(unsigned short)
              << ',' << bytes << ',' << architecture
              << ',' << total;
    const auto& lookout = terrain::coast.terraces.front();
    const auto& stair = *std::ranges::max_element(d.stairs, {}, &streets::Stairway::run);
    for (auto origin :
         {lookout.center, lookout.center - Vector2{0, lookout.radius}, stair.at(stair.run() + 1),
          stair.at(stair.begin(stair.flights / 2) - streets::Stairway::landing / 2)})
        visibility(field, shells, origin).write();
    std::cout << '\n';
    if (!audit.good()) std::cerr << "Invalid district " << seed << '\n';
    return audit.good();
}
} // namespace
int main(int argc, char** argv) { return survey::run(argc, argv, "building-metrics", header, report); }

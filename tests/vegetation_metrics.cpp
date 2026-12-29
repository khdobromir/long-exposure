#include "vegetation.hpp"
#include "region.hpp"
#include "survey.hpp"

#include <set>

namespace {
using namespace survey;
using vegetation::Kind;

struct Audit {
    int duplicate{}, ground{}, trunks{}, building{}, paths{}, boundaries{}, supports{}, lines{}, geometry{};
    float separation = 100, street = 100, wire = 100;
    Id vertices{}, triangles{};
    void check(const buildings::Batch& b) {
        const auto n = b.colors.size();
        const auto& m = b.surface;
        vertices += n;
        triangles += m.indices.size() / 3;
        geometry += !n || n > 65536 || m.positions.size() != n * 3 || m.normals.size() != n * 3 ||
                    b.uv.size() != n * 2 || m.indices.empty() || m.indices.size() % 3;
        for (auto index : m.indices)
            geometry += index >= n;
        for (auto c : b.colors)
            geometry += c.a > vegetation::tag(vegetation::Finish::evergreen_leaf);
        for (const auto* values : {&m.positions, &m.normals, &b.uv})
            for (float x : *values)
                geometry += !std::isfinite(x);
    }
    int flags() const {
        return duplicate + ground + trunks + building + paths + boundaries + supports + lines + geometry;
    }
};

float gap(Vector2 p, Vector2 a, Vector2 b) {
    const auto d = b - a;
    return Vector2Distance(
        p,
        a + d * std::clamp(Vector2DotProduct(p - a, d) / std::max(.000001f, Vector2LengthSqr(d)), 0.f, 1.f));
}

void header() {
    std::cout
        << "seed,broadleaf,deciduous,spire,pine,shrub,hedge,pot,herb,mature,terrace,trees,regional_groups,"
           "vertices,triangles,draws,trunk_gap_m,road_gap_m,cable_gap_m,duplicate,ground,trunk,architecture,"
           "roads,"
           "walls,supports,lines,geometry,flags,local_mesh_ms,regional_mesh_ms\n";
}

bool report(terrain::Seed seed) {
    const auto raw = terrain::generate(seed);
    const auto network = roads::generate(raw);
    const auto district = streets::grow(raw, network.graph, seed);
    auto field = integrate(raw, district.graph, terrain::coast, {}, district.stairs).field;
    field.develop(parcels::develop(field, district, seed));
    field.build(district, seed);
    const auto& plan = *field.development();
    const auto& town = *field.architecture();
    const auto& plants = field.plants()->plants;
    const auto region = coast::generate(field, seed);
    auto start = Clock::now();
    const auto batches = vegetation::mesh(plants);
    const auto local = elapsed(start);
    start = Clock::now();
    const auto woods = vegetation::woodland(region.land, seed);
    const auto distant = elapsed(start);
    Audit a;
    for (const auto& part : woods)
        a.check(part);
    const auto groups = a.vertices / 10;
    for (const auto& part : batches)
        a.check(part);
    std::set<std::uint64_t> ids;
    std::array<int, 8> counts{};
    int mature = 0, pads = 0, trees = 0;
    // Invert the production search. Visit plants around each road or obstacle.
    std::vector<std::vector<Id>> bins(plan.bins.size());
    for (Id i = 0; i < plants.size(); ++i) {
        const auto& p = plants[i];
        ++counts.at(static_cast<Id>(p.kind));
        mature += p.height >= 6;
        pads += plan.platform(p.base) != nullptr;
        a.duplicate += !ids.insert(p.id).second;
        a.ground += std::abs(field.ground(p.base.x, p.base.y) - p.ground) > .001f;
        const float reach = p.spread + 3;
        const Vector2 e{reach, reach};
        plan.visit({p.base - e, p.base - e, p.base + e, p.base + e}, [&](Id k) { bins[k].push_back(i); });
        if (!p.tree()) continue;
        ++trees;
        for (int j = 0; j < 12; ++j) {
            const auto theta = static_cast<float>(j) * PI / 6;
            const auto q = p.base + Vector2{std::cos(theta), std::sin(theta)} * (p.radius() * 1.46f);
            a.ground += std::abs(field.ground(q.x, q.y) - p.ground) > 1.5f * p.radius();
        }
        for (Id j = 0; j < i; ++j) {
            const auto& other = plants[j];
            if (!other.tree()) continue;
            const auto d = Vector2Distance(p.base, other.base) - p.radius() - other.radius();
            a.trunks += d < .60f;
            a.separation = std::min(d, a.separation);
        }
    }
    auto visit = [&](Vector2 u, Vector2 v, float width, auto test) {
        const Vector2 e{width, width};
        plan.visit({u - e, u + e, v - e, v + e}, [&](Id k) {
            for (auto id : bins[k])
                test(plants[id]);
        });
    };
    for (const auto& road : district.graph.edges)
        for (Id j = 1; j < road.line.size(); ++j) {
            const auto u = road.line[j - 1].xz, v = road.line[j].xz;
            const float half = road.design.width * .5f;
            visit(u, v, half, [&](const auto& p) {
                const float d = gap(p.base, u, v) - half - (p.tree() ? p.radius() : .0f);
                a.street = std::min(a.street, d);
                a.paths += d < .28f;
            });
        }
    for (Id i = 0; i < plan.sites.size(); ++i) {
        const auto& site = plan.sites[i];
        const auto& b = town.lots[i];
        if (b.view_gap) continue;
        const parcels::Bounds box(site.shape());
        visit(box.low, box.high, 0, [&](const auto& p) {
            const auto q = site.local(p.base);
            b.solids([&](buildings::Rect rect, float low, float high) {
                if (site.level + low > p.ground + p.height * 1.08f || site.level + high < p.ground) return;
                const auto near = Vector2Clamp(q, {rect.left, rect.front}, {rect.right, rect.back});
                a.building += Vector2Distance(near, q) < p.spread;
            });
        });
    }
    for (const auto& w : town.boundaries)
        visit(w.a, w.b, 0, [&](const auto& p) {
            if (p.tree()) a.boundaries += gap(p.base, w.a, w.b) < p.radius() + w.half + .6f;
        });
    for (const auto& s : town.utilities.supports)
        visit(s.base, s.base, 0,
              [&](const auto& p) { a.supports += Vector2Distance(p.base, s.base) < s.radius + p.spread; });
    for (const auto& line : town.utilities.spans) {
        auto last = line.a;
        for (int i = 1; i <= line.segments; i++) {
            const auto q = line.point(static_cast<float>(i) / static_cast<float>(line.segments));
            const Vector2 u{last.x, last.z}, v{q.x, q.z};
            visit(u, v, 0, [&](const auto& p) {
                const float dy = std::max(std::min(last.y, q.y) - p.ground - p.height * 1.08f,
                                          p.ground - std::max(last.y, q.y));
                const float d = std::max(gap(p.base, u, v) - p.spread, dy) - line.radius;
                a.wire = std::min(d, a.wire);
                a.lines += d < .15f;
            });
            last = q;
        }
    }
    std::cout << seed;
    for (auto count : counts)
        std::cout << ',' << count;
    std::cout << ',' << mature << ',' << pads << ',' << trees << ',' << groups << ',' << a.vertices << ','
              << a.triangles << ',' << batches.size() + woods.size() << ',' << a.separation << ',' << a.street
              << ',' << a.wire << ',' << a.duplicate << ',' << a.ground << ',' << a.trunks << ','
              << a.building << ',' << a.paths << ',' << a.boundaries << ',' << a.supports << ',' << a.lines
              << ',' << a.geometry << ',' << a.flags() << ',' << local << ',' << distant << '\n';
    return a.flags() == 0;
}
} // namespace
int main(int argc, char** argv) {
    return survey::run(argc, argv, "vegetation-metrics", header, report);
}

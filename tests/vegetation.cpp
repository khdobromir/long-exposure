#include "vegetation_checks.hpp"
#include "exploration.hpp"

#include <cstdlib>
#include <iostream>
#include <set>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void contact(terrain::Field& field, const vegetation::Plant& tree) {
    const auto p = tree.base;
    const auto distance = [&](const Observer& o) {
        const auto eye = o.view().position;
        return Vector2Distance(p, {eye.x, eye.z});
    };
    const float limit = tuning::radius + tree.radius();
    const Ray ray{{p.x, tree.ground + .6f, p.y + 1}, {0, 0, -1}};
    float reach = .5f;
    require(!survey::planting_hit(field, ray, reach), "trunk beyond the target");
    reach = 1.f;
    require(survey::planting_hit(field, ray, reach) && reach < .9f, "solid trunk in survey");
    Observer walker(field, {{p.x, 0, p.y + 1}, 0});
    for (int i = 0; i < 10; ++i)
        walker.update({.forward = true}, .1f, true, {}, &field);
    require(std::abs(distance(walker) - limit) < .002f, "stop at trunk");
    walker.update({.forward = true, .right = true}, .1f, true, {}, &field);
    require(distance(walker) >= limit - .001f && walker.view().position.x > p.x + .05f, "slide");
    field.show_plants(false);
    Observer camera(field, {{p.x, 0, p.y}, 35, -7, 37});
    require(distance(camera) < .001f, "disabled trunk");
    camera.update({.toggle = true}, 0, true, {}, &field);
    field.show_plants(true);
    camera.resettle(field);
    require(camera.view().position.y > tree.ground + tree.height * .45f, "lift out of trunk");
    camera.update({.down = true, .fast = true}, .1f, true, {}, &field);
    require(camera.view().position.y > tree.ground + tree.height * .45f, "flight above trunk");
    camera.update({.toggle = true}, .1f, true, {}, &field);
    camera.update({}, .1f, true, {}, &field);
    require(!camera.aerial() && distance(camera) >= limit - .001f && camera.view().fov == 37,
            "safe walking return");
}
} // namespace

int main() {
    constexpr unsigned seed = 42;
    const auto raw = terrain::generate(seed);
    const auto network = roads::generate(raw);
    const auto district = streets::grow(raw, network.graph, seed);
    auto field = roads::integrate(raw, district.graph, terrain::coast, {}, district.stairs).field;
    field.develop(parcels::develop(field, district, seed));
    require(!field.plants(), "vacant plots");
    field.build(district, seed);
    const auto* planting = field.plants();
    require(planting && !planting->plants.empty(), "missing vegetation");
    const auto repeat = vegetation::place(field, district, seed);
    require(repeat.plants == planting->plants, "repeatable planting");
    std::set<std::uint64_t> ids;
    std::array<int, 8> counts{};
    for (const auto& p : planting->plants) {
        require(ids.insert(p.id).second, "duplicate identity");
        ++counts.at(static_cast<std::size_t>(p.kind));
        require(std::abs(field.ground(p.base.x, p.base.y) - p.ground) < .001f, "floating roots");
        if (!p.tree()) continue;
        const auto parts = vegetation::mesh({&p, 1});
        bool tagged = false;
        const auto expected = p.kind == vegetation::Kind::deciduous
            ? vegetation::Finish::autumn_leaf : vegetation::Finish::evergreen_leaf;
        require(vegetation::cutout(vegetation::tag(expected)), "tree finish must use the leaf mask");
        for (const auto& part : parts) {
            for (const auto c : part.colors) {
                require(c.a == vegetation::tag(expected) || c.a == vegetation::tag(vegetation::Finish::bark),
                        "tree species material tag");
                tagged |= c.a == vegetation::tag(expected);
            }
            const auto& v = part.surface.positions;
            for (std::size_t i = 0; i < v.size(); i += 3) {
                const float y = v[i + 1] - p.ground;
                const float d = Vector2Distance(p.base, {v[i], v[i + 2]});
                require(d <= p.spread + .0001f && y <= 1.08f * p.height, "tree exceeds clearance");
                if (y < 0)
                    require(std::abs(d - 1.46f * p.radius()) < .001f, "root flare depends on spread");
            }
        }
        require(tagged, "tree has no crown material");
    }
    for (int count : counts)
        require(count > 0, "missing plant family");
    const auto a = vegetation::mesh(planting->plants);
    const auto b = vegetation::mesh(repeat.plants);
    require(!a.empty() && a.size() == b.size(), "missing mesh");
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto& m = a[i].surface;
        const auto size = a[i].colors.size();
        require(size <= 65536 && m.positions.size() == 3 * size && m.normals.size() == 3 * size &&
                    a[i].uv.size() == 2 * size && !m.indices.empty() && m.indices.size() % 3 == 0,
                "attributes");
        require(m.positions == b[i].surface.positions && m.indices == b[i].surface.indices &&
                    m.normals == b[i].surface.normals && a[i].uv == b[i].uv,
                "repeatable geometry");
        for (std::size_t j = 0; j < size; ++j) {
            require(ColorIsEqual(a[i].colors[j], b[i].colors[j]) &&
                        a[i].colors[j].a <= vegetation::tag(vegetation::Finish::evergreen_leaf), "leaf finish");
        }
        for (const auto* values : {&m.positions, &m.normals, &a[i].uv})
            for (float x : *values)
                require(std::isfinite(x), "nonfinite vertex");
        for (auto index : m.indices)
            require(index < size, "invalid index");
    }
    const auto tree = std::ranges::max_element(planting->plants, {}, &vegetation::Plant::height);
    contact(field, *tree);
    field.show_buildings(false);
    require(!field.plants(), "hidden district has trunks");
    field.show_buildings(true);
    require(field.plants() == planting, "restored district");
}

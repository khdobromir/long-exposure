#include "buildings.hpp"

namespace buildings {
namespace {
using namespace infrastructure;

constexpr Vector3 up{0, 1, 0};
constexpr Color steel{125, 138, 145, 255}, iron{59, 71, 79, 255}, dark{45, 52, 61, 255},
    porcelain{180, 199, 196, 255}, amber{229, 106, 38, 255}, light{237, 230, 200, 255};

Vector3 direction(Vector2 p) {
    return {p.x, 0, p.y};
}

struct Meshes {
    std::vector<Batch> batches;
    Batch& reserve(int count) {
        if (batches.empty() || batches.back().colors.size() + static_cast<Id>(count) > 65536)
            batches.emplace_back();
        return batches.back();
    }
    static void vertex(Batch& b, Vector3 p, Vector3 n, Color c, float u, float v) {
        auto& m = b.surface;
        m.positions.insert(m.positions.end(), {p.x, p.y, p.z});
        m.normals.insert(m.normals.end(), {n.x, n.y, n.z});
        b.uv.insert(b.uv.end(), {u, v});
        b.colors.push_back(c);
    }
    static void triangle(Batch& b, int i, int j, int k) {
        for (auto index : {i, j, k})
            b.surface.indices.push_back(static_cast<unsigned short>(index));
    }

    // Indexed rings keep the small round fittings cheap. Each end has its own flat normal.
    void tube(Vector3 a, Vector3 b, float r, float end, Color c, int sides = 6,
              Finish finish = Finish::plain) {
        const auto axis = Vector3Normalize(b - a);
        const auto x = Vector3Normalize(Vector3Perpendicular(axis));
        const auto y = Vector3CrossProduct(axis, x);
        auto& batch = reserve(4 * (sides + 1));
        const auto first = static_cast<int>(batch.colors.size());
        c.a = static_cast<unsigned char>(finish);
        for (int i = 0; i <= sides; ++i) {
            const auto t = static_cast<float>(i) / static_cast<float>(sides);
            const auto n = x * std::cos(t * 2 * PI) + y * std::sin(t * 2 * PI);
            vertex(batch, a + n * r, n, c, t, 0);
            vertex(batch, b + n * end, n, c, t, 1);
            vertex(batch, a + n * r, Vector3Negate(axis), c, t, 0);
            vertex(batch, b + n * end, axis, c, t, 1);
            if (!i) continue;
            const auto k = first + i * 4;
            triangle(batch, k - 4, k, k + 1);
            triangle(batch, k - 4, k + 1, k - 3);
            if (i > 1 && i < sides) {
                triangle(batch, first + 2, k + 2, k - 2);
                triangle(batch, first + 3, k - 1, k + 3);
            }
        }
    }
    void bar(Vector3 a, Vector3 b, float r, Color color) { tube(a, b, r, r, color, 5); }
    void box(Vector3 center, Vector3 axis, float length, float width, float height, Color color,
             Finish finish = Finish::plain) {
        auto& batch = reserve(24);
        const auto along = axis * (length / 2);
        const auto across = Vector3CrossProduct(up, axis) * (width / 2);
        const auto rise = up * (height / 2);
        color.a = static_cast<unsigned char>(finish);
        const auto pair = [&](Vector3 d, Vector3 x, Vector3 y) {
            for (float sign : {-1.f, 1.f}) {
                const int start = static_cast<int>(batch.colors.size());
                const auto p = center + d * sign, n = Vector3Normalize(d) * sign;
                vertex(batch, p - x - y * sign, n, color, 0, 0);
                vertex(batch, p + x - y * sign, n, color, 1, 0);
                vertex(batch, p + x + y * sign, n, color, 1, 1);
                vertex(batch, p - x + y * sign, n, color, 0, 1);
                triangle(batch, start, start + 1, start + 2);
                triangle(batch, start, start + 2, start + 3);
            }
        };
        pair(along, across, rise);
        pair(across, rise, along);
        pair(rise, along, across);
    }
    void mirror(const Support& s) {
        const auto f = direction(s.facing);
        const auto normal = Vector3Normalize(f - up * .135f);
        const auto a = s.at(2.62f, .22f);
        bar(s.at(2.61f), a, .047f, iron);
        tube(a - normal * .107f, a, .26f, .395f, iron, 18);
        tube(a, a + normal * .072f, .418f, .418f, amber, 20);
        const auto base = a + normal * .073f;
        const auto x = Vector3CrossProduct(up, f), y = Vector3CrossProduct(normal, x);
        auto& batch = reserve(41);
        const int center = static_cast<int>(batch.colors.size());
        auto tint = porcelain;
        tint.a = static_cast<unsigned char>(Finish::reflector);
        vertex(batch, base + normal * .06f, normal, tint, 0, 0);
        for (int i = 0; i < 20; ++i) {
            const float angle = static_cast<float>(i) * PI * .1f;
            const auto d = x * std::cos(angle) + y * std::sin(angle);
            for (float r : {.5f, 1.f})
                vertex(batch, base + normal * (.06f * (1 - r * r)) + d * (.378f * r),
                       Vector3Normalize(normal + d * (.41f * r)), tint, 0, 0);
            int k = center + 1 + i * 2, j = center + 1 + ((i + 1) % 20) * 2;
            triangle(batch, center, k, j);
            triangle(batch, k, k + 1, j + 1);
            triangle(batch, k, j + 1, j);
        }
        box(s.at(1.59f, .067f), f, .044f, .19f, .51f, light);
        box(s.at(1.78f, .094f), f, .016f, .144f, .07f, amber);
    }

    void lamp(const Support& s) {
        const bool avenue = s.kind == Kind::mast;
        const float reach = avenue ? 1.84f : s.kind == Kind::pole ? 1.04f : .72f;
        const float h = avenue ? 6.24f : s.kind == Kind::pole ? 4.7f : s.height - .45f;
        const auto f = direction(s.facing);
        bar(s.at(h), s.at(h + .32f, reach * .74f), avenue ? .063f : .044f, steel);
        bar(s.at(h + .32f, reach * .74f), s.at(h + .32f, reach), .043f, iron);
        if (avenue) bar(s.at(h - .42f), s.at(h + .21f, reach * .49f), .034f, iron);
        box(s.at(h + .32f, reach), f, avenue ? .85f : .58f, avenue ? .36f : .25f, .125f, iron);
        box(s.at(h + .232f, reach + .04f), f, avenue ? .69f : .46f, avenue ? .3f : .21f, .065f, light, Finish::luminaire);
        tube(s.at(h - .075f), s.at(h + .075f), s.radius + .009f, s.radius + .009f, iron, 9);
    }

    void pole(const Support& s) {
        const auto f = direction(s.facing);
        const auto side = Vector3CrossProduct(up, f);
        const float crown = s.height - .20f;
        if (s.primary) {
            box(s.at(crown - .29f, .42f), f, 1.98f, .122f, .114f, iron);
            bar(s.at(crown - .94f), s.at(crown - .32f, 1.06f), .032f, steel);
            for (float x : conductors) {
                const auto p = s.at(crown, x);
                bar(p - up * .27f, p + up * .046f, .054f, porcelain);
                tube(p - up * .151f, p - up * .091f, .091f, .074f, porcelain);
                bar(p - up * .055f, p, .069f, iron);
            }
        }
        for (float h : {bundle, bundle + .47f}) {
            box(s.at(h - .04f, .088f), f, .52f, .107f, .1f, iron);
            bar(s.at(h - .065f, h == bundle ? .22f : .27f), s.at(h + .064f, h == bundle ? .22f : .27f), .06f,
                steel);
        }
        for (int i = 0; i < s.drops; ++i) {
            const auto p = s.at(tap - .24f * static_cast<float>(i));
            tube(p - up * .046f, p + up * .046f, .159f, .159f, dark, 8);
        }
        if (s.links > 2) tube(s.at(bundle - .09f), s.at(bundle + .09f), .154f, .154f, dark, 8);
        if (s.sleeve) tube(s.at(.62f), s.at(1.52f), .184f, .18f, dark, 12, Finish::sleeve);
        if (!s.transformer && s.links < 3) return;
        const auto box_center = s.at(5.55f, -.209f);
        box(box_center, f, .21f, .42f, .54f, steel);
        box(box_center - f * .115f, f, .028f, .36f, .42f, iron);
        // A loop of spare line below the joint box.
        auto last = box_center - up * .23f;
        for (int i = 1; i <= 10; ++i) {
            const float a = static_cast<float>(i) * PI * .2f;
            const auto next = box_center + side * (.235f * std::sin(a)) + up * (.235f * std::cos(a) - .465f);
            bar(last, next, .022f, dark);
            last = next;
        }
        if (!s.transformer) return;
        const auto tank = s.at(7.84f) + side * .43f;
        box(s.at(7.79f) + side * .3f, side, .88f, .24f, .105f, iron);
        bar(s.at(7.39f), tank - up * .07f, .041f, iron);
        tube(tank, tank + up * .89f, .292f, .292f, steel, 10);
        for (float h : {.07f, .86f})
            tube(tank + up * h, tank + up * (h + .06f), .326f, .326f, iron, 10);
        for (float x : {-.14f, .14f}) {
            auto p = tank + up * .91f + f * x;
            bar(p, p + up * .165f, .056f, porcelain);
            const auto elbow = s.at(crown - .46f, x * 3) + side * .34f;
            bar(p + up * .15f, elbow, .019f, dark);
            bar(elbow, s.at(crown - .25f, x * 3), .019f, dark);
        }
    }

    void support(const Support& s) {
        const bool utility = s.kind == Kind::pole;
        const Color color = utility ? Color{171, 169, 159, 255} : s.kind == Kind::mirror ? amber : steel;
        tube(s.at(-.17f), s.at(s.height), s.radius, utility ? .092f : s.radius * .79f, color,
             utility ? 10 : 8);
        if (s.kind == Kind::mirror) {
            mirror(s);
            return;
        }
        tube(s.at(-.15f), s.at(.19f), s.radius + .036f, s.radius + .03f, utility ? steel : iron, 9);
        if (s.lamp) lamp(s);
        if (utility) pole(s);
        if (s.kind == Kind::mast) {
            tube(s.at(cross_height - .086f), s.at(cross_height + .086f), .155f, .155f, iron, 8);
            bar(s.at(cross_height - .25f, .86f), s.at(cross_height - .137f, .46f), .077f, porcelain);
            if (s.facing.y > 0) {
                box(s.at(6.6f, -.14f), direction(s.facing), .36f, .118f, .14f, iron);
                for (int i = 0; i < s.drops; ++i) {
                    const auto p = s.at(5.8f - .24f * static_cast<float>(i));
                    tube(p - up * .05f, p + up * .05f, .14f, .14f, dark, 8);
                }
            }
            tube(s.at(1.09f), s.at(1.21f), .134f, .134f, iron, 8);
            tube(s.at(1.11f), s.at(1.16f), .136f, .136f, light, 8);
        }
    }

    void fittings(const Span& w, const parcels::Plan& plan) {
        if (w.line == Line::service) {
            const auto f = direction(plan.sites[w.to].inward);
            box(w.b + f * .23f - up * .17f, f, .096f, .115f, .52f, steel);
            bar(w.b, w.b + f * .23f, .038f, iron);
            bar(w.b - up * .072f, w.b + up * .072f, .056f, porcelain);
            bar(w.b + f * .20f - up * .41f, w.b + f * .20f - up * 1.05f, .024f, steel);
            bar(w.b + f * .20f - up * 1.05f, w.b + f * .27f - up * 1.05f, .024f, iron);
        } else if (w.line == Line::suspension) {
            const auto center = (w.a + w.b) * .5f;
            const auto width = Vector3Distance(w.a, w.b);
            for (float side : {-1.f, 1.f}) {
                const float t = .5f + side * roads::track_offset / width;
                const float n = static_cast<float>(w.segments);
                const float k = std::floor(t * n);
                const auto top = Vector3Lerp(w.point(k / n), w.point((k + 1) / n), t * n - k);
                const auto bottom = Vector3{top.x, center.y - cross_height + contact_height, top.z};
                bar(bottom, top, .027f, iron);
                bar(top - up * .31f, top - up * .12f, .067f, porcelain);
                box(bottom + up * .036f, {1, 0, 0}, .36f, .077f, .072f, iron);
                box(top, {1, 0, 0}, .091f, .183f, .09f, dark);
            }
        }
    }

    void ribbon(const Span& w) {
        auto& batch = reserve((w.segments + 1) * 2);
        const int first = static_cast<int>(batch.colors.size());
        const Color color = w.line == Line::contact         ? Color{69, 64, 59, 255}
                            : w.line == Line::communication ? dark
                                                            : Color{61, 69, 80, 255};
        for (int i = 0; i <= w.segments; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(w.segments);
            const auto point = w.point(t);
            const auto tangent = w.b - w.a - up * (4 * w.sag * (1 - 2 * t));
            for (float side : {-1.f, 1.f})
                vertex(batch, point, tangent, color, side, w.radius);
            if (!i) continue;
            const int k = first + 2 * i;
            triangle(batch, k - 2, k, k + 1);
            triangle(batch, k - 2, k + 1, k - 1);
        }
    }
};
} // namespace

StreetMeshes build_utilities(const Layout& town, const parcels::Plan& plan) {
    Meshes hardware, wires;
    for (const auto& s : town.utilities.supports)
        hardware.support(s);
    for (const auto& w : town.utilities.spans) {
        hardware.fittings(w, plan);
        wires.ribbon(w);
    }
    return {std::move(hardware.batches), std::move(wires.batches)};
}
} // namespace buildings

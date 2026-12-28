#include "buildings.hpp"

namespace buildings {
namespace {
using parcels::Batch;
using parcels::Id;
constexpr Color concrete{128, 126, 119, 255}, fascia{55, 53, 56, 255}, soffit{106, 88, 73, 255},
    flashing{178, 178, 168, 255}, door{63, 52, 48, 255}, shopfront{64, 85, 96, 255};
constexpr float thickness = .16f;

struct Mason {
    std::vector<Batch>& batches;
    const parcels::Site& site;
    const Building& b;

    Vector3 point(float x, float y, float z) const {
        auto p = site.at(x, z);
        return {p.x, site.level + y, p.y};
    }

    // Repeat the last corner for a triangle. The fourth attribute marks roof
    // planes (-2), unshaded trim (-1), or distance below a wall's top edge.
    void face(Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color, float shade = -1) {
        if (batches.empty() || batches.back().surface.positions.size() / 3 > 65532) batches.emplace_back();
        auto& batch = batches.back();
        auto& mesh = batch.surface;
        const auto n = Vector3Normalize(Vector3CrossProduct(c - a, d - a));
        const auto start = static_cast<unsigned short>(mesh.positions.size() / 3);
        const auto vertex = [&](Vector3 p) {
            mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
            mesh.normals.insert(mesh.normals.end(), {n.x, n.y, n.z});
            batch.material.insert(batch.material.end(), {color.r / 255.f, color.g / 255.f, color.b / 255.f,
                                                         shade < 0 ? shade : site.level + shade - p.y});
        };
        vertex(a);
        vertex(c);
        vertex(d);
        const auto next = static_cast<unsigned short>(start + 2);
        mesh.indices.insert(mesh.indices.end(), {start, static_cast<unsigned short>(start + 1), next});
        if (d != e) {
            vertex(e);
            mesh.indices.insert(mesh.indices.end(), {start, next, static_cast<unsigned short>(start + 3)});
        }
    }

    std::array<Vector3, 4> ring(Rect q, float y) const {
        return {point(q.left, y, q.front), point(q.right, y, q.front), point(q.right, y, q.back),
                point(q.left, y, q.back)};
    }
    void sides(Rect q, float low, float high, Color color, Id begin = 0, float shade = -1) {
        const auto a = ring(q, low), c = ring(q, high);
        for (Id i = begin; i < 4; i++) {
            const Id j = (i + 1) % 4;
            face(a[i], c[i], c[j], a[j], color, shade);
        }
    }
    void lid(Rect q, float y, Color color) {
        auto [a, c, d, e] = ring(q, y);
        face(a, e, d, c, color, -2);
    }
    void rim(Rect outer, Rect inner, float y, Color color, bool down = false) {
        auto a = ring(outer, y), c = ring(inner, y);
        const bool flush[]{outer.front == inner.front, outer.right == inner.right, outer.back == inner.back,
                           outer.left == inner.left};
        for (Id i = 0; i < 4; i++) {
            const Id j = (i + 1) % 4;
            if (flush[i]) continue;
            if (down)
                face(a[i], a[j], c[j], c[i], color);
            else
                face(a[i], c[i], c[j], a[j], color, -2);
        }
    }

    void walls() {
        const Rect q = b.base;
        const float plinth = b.business() ? .18f : .34f;
        sides(q, 0, plinth, concrete, 1);
        sides(q, plinth, b.first, b.siding, 1, b.first);
        const auto panel = [&](float l, float r, float y, float top, Color color, float shade = -1) {
            face(point(l, y, q.front), point(l, top, q.front), point(r, top, q.front), point(r, y, q.front),
                 color, shade);
        };
        const float x = site.gate.x;
        const float w = b.business() ? std::min(q.width() * .34f, 2.4f) : .5f;
        const float left = std::max(q.left + .13f, x - w), right = std::min(q.right - .13f, x + w);
        const float lintel = b.lintel() - .14f;
        for (auto [l, r] : {std::pair{q.left, left}, std::pair{right, q.right}}) {
            panel(l, r, 0, plinth, concrete);
            panel(l, r, plinth, lintel, b.siding, b.canopy.width() > 0 ? b.lintel() : b.first);
        }
        panel(left, right, 0, lintel, b.business() ? shopfront : door);
        panel(q.left, q.right, lintel, b.first, b.siding, b.first);
        if (b.canopy.width() > 0) {
            auto [l, r, br, bl] = ring(b.canopy, b.lintel());
            const Vector3 slope{0, b.roof == Roof::flat ? 0.f : .16f, 0}, up{0, .13f, 0};
            br += slope;
            bl += slope;
            face(l, r, br, bl, soffit);
            face(l + up, bl + up, br + up, r + up, b.cap, -2);
            face(l, l + up, r + up, r, fascia);
            face(r, r + up, br + up, br, fascia);
            face(bl, bl + up, l + up, l, fascia);
        }
        if (b.floors == 1) return;
        if (b.skirt()) {
            const auto outside = b.cover();
            rim(outside, q, b.first - .34f, soffit, true);
            sides(outside, b.first - .34f, b.first - .22f, fascia);
            const auto apron = ring(outside, b.first - .22f), wall = ring(q, b.first);
            for (Id i = 0; i < 4; i++) {
                const auto j = (i + 1) % 4;
                face(apron[i], wall[i], wall[j], apron[j], b.cap, -2);
            }
        }
        if (b.upper.front < q.front)
            rim(b.upper, q, b.first, soffit, true);
        else
            rim(q, b.upper, b.first, b.cap);
        for (int i = 1; i < b.floors; i++) {
            const float low = b.first + static_cast<float>(i - 1) * b.floor,
                        high = b.first + static_cast<float>(i) * b.floor;
            if (b.business() && b.family != Family::shop) {
                const bool apartment = b.family == Family::apartment;
                const float slab = low + (apartment ? .68f : .30f);
                sides(b.upper, low, slab, apartment ? b.plaster : b.siding);
                auto inset = b.upper;
                inset.front += apartment ? .86f : .28f;
                rim(b.upper, inset, slab, concrete);
                sides(inset, slab, high, b.plaster, 1, high);
                auto [a, c, d, e] = ring(inset, slab);
                const Vector3 up{0, high - slab, 0};
                face(a, a + up, c + up, c, apartment ? concrete : b.plaster, high);
                rim(b.upper, inset, high, soffit, true);
            } else
                sides(b.upper, low, high, b.plaster, 0, high);
        }
    }
    void flat() {
        const Rect inner = b.upper.expand(-.16f);
        const float deck = b.deck(), top = deck + b.rise;
        sides(b.upper, deck, top, b.plaster);
        rim(b.upper, inner, top, flashing);
        sides(inner, top, deck, concrete);
        if (b.access.width() > 0) {
            rim(inner, b.access, deck, b.cap);
            sides(b.access, deck, b.height() - .17f, b.plaster);
            sides(b.access, b.height() - .17f, b.height(), flashing);
            lid(b.access, b.height(), b.cap);
        } else
            lid(inner, deck, b.cap);
    }

    void pitched() {
        const auto q = b.cover();
        const float w = (b.across ? q.depth() : q.width()) / 2, d = (b.across ? q.width() : q.depth()) / 2;
        const auto at = [&](float x, float z, float h = 0.f) {
            return point((q.left + q.right) / 2 + (b.across ? z : x), b.deck() + h,
                         (q.back + q.front) / 2 + (b.across ? -x : z));
        };
        const float rise = b.rise - thickness;
        const Vector3 up{0, thickness, 0};
        if (b.roof == Roof::hip) {
            // Short hips leave a ridge even on near-square pads.
            const float ridge = d - .78f * w;
            const auto a = at(-w, -d, thickness), c = at(w, -d, thickness), e = at(w, d, thickness),
                       f = at(-w, d, thickness);
            const auto front = at(0, -ridge, b.rise), back = at(0, ridge, b.rise);
            face(a, f, back, front, b.cap, -2);
            face(front, back, e, c, b.cap, -2);
            face(a, front, c, c, b.cap, -2);
            face(f, e, back, back, b.cap, -2);
            sides(q, b.deck(), b.deck() + thickness, fascia);
            rim(q, b.upper, b.deck(), soffit, true);
            return;
        }
        const bool shed = b.roof == Roof::shed;
        const float edge = b.eave * rise / (shed ? 2 * w : w);
        const float u = w - b.eave, v = d - b.eave;
        const auto a = at(-u, -v), c = at(u, -v), e = at(u, v), f = at(-u, v);
        const auto l = at(-u, -v, edge), r = at(u, -v, shed ? rise - edge : edge);
        const auto lb = at(-u, v, edge), rb = at(u, v, shed ? rise - edge : edge);
        face(a, l, r, c, b.plaster);
        face(c, r, rb, e, b.plaster);
        face(e, rb, lb, f, b.plaster);
        face(f, lb, l, a, b.plaster);
        if (!shed) {
            face(l, at(0, -v, rise), r, r, b.plaster);
            face(rb, at(0, v, rise), lb, lb, b.plaster);
        }
        const auto plane = [&](float x, float y, float right, float high) {
            auto p = at(x, -d, y), s = at(x, d, y), t = at(right, d, high), end = at(right, -d, high);
            face(p + up, s + up, t + up, end + up, b.cap, -2);
            face(p, end, t, s, soffit);
            face(p, p + up, end + up, end, fascia);
            face(t, t + up, s + up, s, fascia);
            if (x == -w) face(s, s + up, p + up, p, fascia);
            if (right == w) face(end, end + up, t + up, t, fascia);
        };
        plane(-w, 0, shed ? w : 0, rise);
        if (!shed) plane(0, rise, w, 0);
    }
};
} // namespace

// The land mask already covers approaches. Use its spare alpha for soft contact on the pad.
void shade_pads(std::span<Color> mask, const parcels::Plan& plan, const Layout& layout) {
    const auto& map = plan.map;
    for (Id i = 0; i < plan.sites.size(); i++) {
        const auto& b = layout.lots[i];
        if (b.view_gap) continue;
        const auto& s = plan.sites[i];
        const parcels::Bounds bounds(s.shape());
        for (int z = static_cast<int>(bounds.low.y + map.grid.half_z());
             z < map.grid.nz && map.center(0, z).y < bounds.high.y + 1; z++)
            for (int x = static_cast<int>(bounds.low.x + map.grid.half_x());
                 x < map.grid.nx && map.center(x, 0).x < bounds.high.x + 1; x++) {
                const auto p = s.local(map.center(x, z));
                const auto q = b.base;
                const float distance =
                    std::max({0.f, q.left - p.x, p.x - q.right, q.front - p.y, p.y - q.back});
                auto& cell = mask[static_cast<Id>(z * map.grid.nx + x)];
                cell.a = std::min(cell.a, static_cast<unsigned char>(144 + 111 * std::min(1.f, distance)));
            }
    }
}

void append(std::vector<Batch>& batches, const parcels::Site& site, const Building& b) {
    if (b.view_gap) return;
    Mason builder{batches, site, b};
    builder.walls();
    if (b.roof == Roof::flat)
        builder.flat();
    else
        builder.pitched();
}
} // namespace buildings

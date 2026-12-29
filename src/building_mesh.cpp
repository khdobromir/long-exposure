#include "building_mesh.hpp"

namespace buildings {
namespace {
void face(std::vector<Batch>& batches, Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color,
          Finish finish, float repeats, float top) {
    if (batches.empty()) {
        batches.emplace_back();
    } else if (batches.back().colors.size() > 65532) {
        // Only a district exhausts a batch. Keep single-house queries small.
        auto& next = batches.emplace_back();
        constexpr std::size_t capacity = 65536;
        next.colors.reserve(capacity);
        next.uv.reserve(capacity * 2);
        next.surface.positions.reserve(capacity * 3);
        next.surface.normals.reserve(capacity * 3);
        next.surface.indices.reserve(capacity * 3 / 2);
    }
    auto& batch = batches.back();
    auto& mesh = batch.surface;
    const auto n = Vector3Normalize(Vector3CrossProduct(c - a, d - a));
    const auto start = static_cast<unsigned short>(batch.colors.size());
    color.a = static_cast<unsigned char>(finish);
    // Keep graphics circular even on narrow, perpendicular sign housings.
    const bool sign = finish == Finish::signboard || finish == Finish::diamond || finish == Finish::sunrise ||
                      finish == Finish::banner;
    const float aspect = sign ? Vector3Distance(a, e) / Vector3Distance(a, c) : 1.f;
    const auto vertex = [&](Vector3 p, float u, float v) {
        mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
        mesh.normals.insert(mesh.normals.end(), {n.x, n.y, n.z});
        batch.colors.push_back(color);
        batch.uv.insert(batch.uv.end(),
                        {sign ? (u - .5f) * aspect : u, top < 0 ? v : top - p.y});
    };
    vertex(a, 0, 0);
    vertex(c, 0, 1);
    vertex(d, repeats, 1);
    const auto next = static_cast<unsigned short>(start + 2);
    mesh.indices.insert(mesh.indices.end(), {start, static_cast<unsigned short>(start + 1), next});
    if (d != e) {
        vertex(e, repeats, 0);
        mesh.indices.insert(mesh.indices.end(), {start, next, static_cast<unsigned short>(start + 3)});
    }
}

} // namespace

void Builder::quad(Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color, Finish finish, float repeats,
                   float top) const {
    face(batches, a, c, d, e, color, finish, repeats, top < 0 ? -1 : site.level + top);
}

std::vector<Batch> build_boundaries(const Layout& layout) {
    std::vector<Batch> batches;
    constexpr Color coping{72, 76, 80, 255}, sill{157, 151, 136, 255};
    const Boundary* previous = nullptr;
    for (const auto& w : layout.boundaries) {
        const float length = Vector2Distance(w.a, w.b);
        const auto axis = (w.b - w.a) / length;
        const Vector2 normal{-axis.y, axis.x};
        const auto box = [&](float start, float stop, float half, float bottom, float top, Color color,
                             Finish finish = Finish::plain, float offset = 0) {
            const auto corner = [&](float t, float side, float y) {
                const auto p = w.a + axis * t + normal * (side + offset);
                return Vector3{p.x, std::lerp(w.low, w.high, t / length) + y, p.y};
            };
            const auto ring = [&](float y) {
                return std::array{corner(start, -half, y), corner(stop, -half, y),
                                  corner(stop, half, y), corner(start, half, y)};
            };
            const auto a = ring(bottom), b = ring(top);
            for (std::size_t i = 0; i < 4; ++i) {
                const auto j = (i + 1) % 4;
                face(batches, a[i], b[i], b[j], a[j], color, finish, i % 2 ? 2 * half : stop - start, -1);
            }
            face(batches, b[0], b[3], b[2], b[1], color, Finish::plain, 1, -1);
            if (bottom > 0) face(batches, a[0], a[1], a[2], a[3], color, Finish::plain, 1, -1);
        };
        const float h = w.height;
        if (w.finish == Finish::metal) {
            box(0, length, w.half, -.43f, .19f, sill, Finish::blockwork);
            const int posts = static_cast<int>(std::ceil(length / 1.65f));
            const bool joined = previous && previous->finish == Finish::metal && previous->b == w.a;
            for (int i = joined ? 1 : 0; i <= posts; ++i) {
                const float t =
                    std::lerp(.08f, length - .08f, static_cast<float>(i) / static_cast<float>(posts));
                box(t - .026f, t + .026f, .026f, .19f, h - .059f, w.color);
            }
            box(0, length, .019f, .47f, .506f, w.color);
            box(0, length, .036f, h - .059f, h, w.color, Finish::metal);
        } else {
            const bool fence = w.finish == Finish::screen;
            const float plinth = std::min(h * .42f, .34f);
            if (fence) box(0, length, w.half, -.43f, plinth, sill, Finish::blockwork);
            const bool course = w.finish == Finish::rendered && h > 1.15f;
            if (course) box(0, length, w.half, -.43f, plinth, sill, Finish::masonry);
            box(0, length, fence ? .052f : w.half, fence || course ? plinth : -.43f, h - .067f, w.color,
                w.finish);
            box(0, length, fence ? .068f : w.half + .014f, h - .067f, h, coping, Finish::metal);
        }
        if (w.mailbox) {
            const float sign = static_cast<float>(w.mailbox);
            const float depth = w.finish == Finish::screen ? .052f : w.half;
            const float y = std::min(h - .15f, 1.13f);
            const Color enamel = w.mailbox > 0 ? Color{142, 52, 40, 255} : Color{51, 65, 69, 255};
            box(.11f, .47f, .06f, y - .30f, y, enamel, Finish::metal, sign * (depth + .058f));
            box(.14f, .44f, .01f, y - .084f, y - .045f, coping, Finish::plain, sign * (depth + .126f));
            box(.09f, .49f, .076f, y, y + .026f, enamel, Finish::metal, sign * (depth + .072f));
        }
        previous = &w;
    }
    return batches;
}

namespace {
using parcels::Id;
constexpr Color concrete{128, 126, 119, 255}, fascia{55, 53, 56, 255}, soffit{106, 88, 73, 255},
    flashing{178, 178, 168, 255}, door{63, 52, 48, 255}, shopfront{64, 85, 96, 255};
constexpr float thickness = .16f;

struct Mason : Builder {
    void face(Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color, float shade = -1,
              Finish trim = Finish::plain) const {
        auto finish = shade == -2 ? Finish::roof : shade < 0 ? Finish::plain : Finish::wall;
        if (detailed && finish == Finish::roof && (a.y != d.y || a.y != c.y))
            finish = b.tiled() ? Finish::tile : Finish::seam;
        if (detailed && shade == -1) finish = trim;
        if (!detailed && shade >= 0) finish = Finish::massing;
        quad(a, c, d, e, color, finish, 1, shade);
    }

    std::array<Vector3, 4> ring(Rect q, float y) const {
        return {point(q.left, y, q.front), point(q.right, y, q.front), point(q.right, y, q.back),
                point(q.left, y, q.back)};
    }
    void sides(Rect q, float low, float high, Color color, Id begin = 0, float shade = -1,
               Finish trim = Finish::plain) {
        const auto a = ring(q, low), c = ring(q, high);
        for (Id i = begin; i < 4; i++) {
            const Id j = (i + 1) % 4;
            face(a[i], c[i], c[j], a[j], color, shade, trim);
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
                face(a[i], a[j], c[j], c[i], color, -1, Finish::soffit);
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
    }

    void transitions() {
        const auto q = b.base;
        if (b.canopy.width() > 0) {
            auto [l, r, br, bl] = ring(b.canopy, b.lintel());
            const Vector3 slope{0, b.roof == Roof::flat ? 0.f : .16f, 0}, up{0, .13f, 0};
            br += slope;
            bl += slope;
            face(l, r, br, bl, soffit, -1, Finish::soffit);
            face(l + up, bl + up, br + up, r + up, b.cap, -2);
            face(l, l + up, r + up, r, fascia, -1, Finish::metal);
            face(r, r + up, br + up, br, fascia, -1, Finish::metal);
            face(bl, bl + up, l + up, l, fascia, -1, Finish::metal);
        }
        if (b.floors == 1) return;
        if (b.skirt()) {
            const auto outside = b.cover();
            rim(outside, q, b.first - .34f, soffit, true);
            sides(outside, b.first - .34f, b.first - .22f, fascia, 0, -1, Finish::metal);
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
                const float slab = low + (apartment && !detailed ? .68f : b.slab());
                sides(b.upper, low, slab, apartment ? b.plaster : b.siding);
                auto inset = b.upper;
                inset.front += b.recess();
                rim(b.upper, inset, slab, concrete);
                if (!detailed) {
                    sides(inset, slab, high, b.plaster, 1, high);
                    auto [a, c, d, e] = ring(inset, slab);
                    const Vector3 up{0, high - slab, 0};
                    face(a, a + up, c + up, c, apartment ? concrete : b.plaster, high);
                }
                rim(b.upper, inset, high, soffit, true);
            } else if (!detailed)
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

    void ridge_cap(Vector3 a, Vector3 c) {
        const auto axis = Vector3Normalize(Vector3{c.x - a.x, 0, c.z - a.z});
        const auto right = Vector3{axis.z, 0, -axis.x} * .118f;
        const Vector3 above{0, .12f, 0}, below{0, .112f, 0};
        const bool hip = a.y != c.y;
        if (hip) {
            a += axis * .16f;
            c.y -= .016f;
        }
        // Chamfer the cap and sink its feet into the pitch.
        const Vector3 section[]{Vector3Negate(right) - below, above * .47f - right, above - right * .54f,
                                above + right * .54f,         right + above * .47f, right - below};
        for (int i = 0; i < 5; ++i) {
            const auto l = section[i], r = section[i + 1];
            quad(a + l, c + l, c + r, a + r, b.cap);
            if (i > 0) {
                quad(a + section[0], a + l, a + r, a + r, fascia);
                quad(c + section[0], c + r, c + l, c + l, fascia);
            }
        }
        quad(a + section[0], a + section[5], c + section[5], c + section[0], fascia);
    }

    void pitched() {
        const auto q = b.cover();
        const float w = (b.across ? q.depth() : q.width()) / 2, d = (b.across ? q.width() : q.depth()) / 2;
        const auto at = [&](float x, float z, float h = 0.f) {
            return point((q.left + q.right) / 2 + (b.across ? z : x), b.deck() + h,
                         (q.back + q.front) / 2 + (b.across ? -x : z));
        };
        const float cap = detailed && b.roof != Roof::shed ? .12f : 0.f;
        const float rise = b.rise - thickness - cap;
        const Vector3 up{0, thickness, 0};
        if (b.roof == Roof::hip) {
            // Short hips leave a ridge even on near-square pads.
            const float ridge = d - .78f * w;
            const auto a = at(-w, -d, thickness), c = at(w, -d, thickness), e = at(w, d, thickness),
                       f = at(-w, d, thickness);
            const auto front = at(0, -ridge, thickness + rise), back = at(0, ridge, thickness + rise);
            if (detailed) {
                ridge_cap(front, back);
                for (auto p : {a, c}) ridge_cap(p, front);
                for (auto p : {e, f}) ridge_cap(p, back);
            }
            face(a, f, back, front, b.cap, -2);
            face(front, back, e, c, b.cap, -2);
            face(a, front, c, c, b.cap, -2);
            face(f, e, back, back, b.cap, -2);
            sides(q, b.deck(), b.deck() + thickness, fascia, 0, -1, Finish::metal);
            rim(q, b.upper, b.deck(), soffit, true);
            return;
        }
        const bool shed = b.roof == Roof::shed;
        const float edge = b.eave * rise / (shed ? 2 * w : w);
        const float u = w - b.eave, v = d - b.eave;
        const auto a = at(-u, -v), c = at(u, -v), e = at(u, v), f = at(-u, v);
        const auto l = at(-u, -v, edge), r = at(u, -v, shed ? rise - edge : edge);
        const auto lb = at(-u, v, edge), rb = at(u, v, shed ? rise - edge : edge);
        face(a, l, r, c, b.plaster, -1, Finish::gable);
        face(c, r, rb, e, b.plaster, -1, Finish::gable);
        face(e, rb, lb, f, b.plaster, -1, Finish::gable);
        face(f, lb, l, a, b.plaster, -1, Finish::gable);
        if (!shed) {
            face(l, at(0, -v, rise), r, r, b.plaster, -1, Finish::gable);
            face(rb, at(0, v, rise), lb, lb, b.plaster, -1, Finish::gable);
        }
        const auto plane = [&](float x, float y, float right, float high) {
            auto p = at(x, -d, y), s = at(x, d, y), t = at(right, d, high), end = at(right, -d, high);
            face(p + up, s + up, t + up, end + up, b.cap, -2);
            face(p, end, t, s, soffit, -1, Finish::soffit);
            face(p, p + up, end + up, end, fascia, -1, Finish::metal);
            face(t, t + up, s + up, s, fascia, -1, Finish::metal);
            if (x == -w) face(s, s + up, p + up, p, fascia, -1, Finish::metal);
            if (right == w) face(end, end + up, t + up, t, fascia, -1, Finish::metal);
        };
        plane(-w, 0, shed ? w : 0, rise);
        if (!shed) {
            plane(0, rise, w, 0);
            if (detailed) ridge_cap(at(0, -d, rise + thickness), at(0, d, rise + thickness));
        }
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

void append(std::vector<Batch>& batches, const parcels::Site& site, const Building& b, bool detailed) {
    if (b.view_gap) return;
    Mason builder{{batches, site, b, detailed}};
    if (detailed)
        facades(builder);
    else
        builder.walls();
    builder.transitions();
    if (b.roof == Roof::flat)
        builder.flat();
    else
        builder.pitched();
}
} // namespace buildings

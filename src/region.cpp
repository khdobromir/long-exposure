#include "region.hpp"
#include "buildings.hpp"
#include "exploration.hpp"

#include <stdexcept>

namespace coast {
namespace {
using terrain::relief_noise;
using terrain::Section;
using terrain::Seed;

float fade(float a, float b, float v) {
    const auto t = std::clamp((v - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

// Each ridge has its own bearing and aspect. Intersecting shoulders share
// one surface. Warp the sampling coordinates before evaluating the ridges.
struct Ridge {
    float x, z, length, width, slope, rise;
};
constexpr Ridge ridges[]{{-520, -1000, 900, 350, .21f, 116},    {-660, -1150, 480, 280, -.6f, 158},
                         {-108, -902, 392, 234, -.46f, 72},     {-1100, -780, 540, 236, -.14f, 76},
                         {-1660, -1240, 450, 650, -.35f, 155},  {-2240, -950, 480, 290, .1f, 78},
                         {947, -834, 408, 240, .48f, 96},       {1130, -780, 370, 214, -.45f, 72},
                         {1520, -1200, 620, 322, -.68f, 147},   {1870, -885, 310, 180, .28f, 55},
                         {1780, -462, 202, 105, -.18f, 31},     {2900, -710, 740, 390, .54f, 90},
                         {-280, -2040, 930, 480, -.32f, 172},   {-890, -2250, 520, 380, .45f, 219},
                         {135, -2330, 640, 395, .52f, 131},     {1070, -2540, 410, 260, -.72f, 88},
                         {-2460, -2580, 1000, 550, -.55f, 267}, {-3250, -1860, 700, 535, .65f, 166},
                         {2400, -2150, 1020, 660, -.6f, 220},   {3800, -1440, 820, 460, .27f, 160},
                         {-1650, -3670, 1530, 550, .4f, 254},   {430, -4180, 1700, 920, -.46f, 315},
                         {2250, -3840, 1370, 540, .35f, 202},   {4050, -2910, 1170, 670, .12f, 254},
                         {-4200, -3340, 900, 1440, -.7f, 354},  {-4880, -1320, 1000, 510, -.2f, 126},
                         {5120, -1290, 1080, 490, -.11f, 138}};

struct Relief {
    const terrain::Field& district;
    Seed seed;

    float operator()(float x, float z) const {
        const float radius = std::max(std::abs(x), std::abs(z));
        if (radius <= 200) return district.sample(x, z).height;
        if (z >= -330 && z < -200 && std::abs(x) <= 400) return -30;
        const float size = std::clamp(radius * .00083f, 1.f, 4.f);
        const float broad = relief_noise(seed + 41, x / 450, z / 450);
        const float shoulder = relief_noise(seed + 42, x / 161, z / 161);
        const float fine = relief_noise(seed + 43, (x + z) / 67, (z - x) / 67);
        const float detail = relief_noise(seed + 44, x / 21, z / 21);
        const float rough = 24 * shoulder + 8 * fine + 2.8f * detail;
        const float u = x + size * (72 * broad + rough);
        const float v = z + size * (62 * relief_noise(seed + 45, x / 301, z / 301) + 32 * shoulder + 8 * fine);
        float h = -32;
        if (z < -330) {
            for (const auto& r : ridges) {
                const float dx = u - r.x, dz = v - r.z;
                if (std::abs(dx) > r.length + r.width || std::abs(dz) > r.length + r.width) continue;
                const float along = (dx + dz * r.slope) / r.length, across = (dz - dx * r.slope) / r.width;
                const float d = (along * along + across * across) / (1 + r.slope * r.slope);
                if (d > 1.3f) continue;
                const float peak = r.rise * (1 - .89f * d - .12f * d * d + .2f * broad) +
                                   rough * (.6f + .4f * size) * fade(1.3f, .6f, d);
                // Rounded saddles where two ridges meet.
                const float k = std::max(0.f, 24 - std::abs(peak - h));
                h = std::max(h, peak) + k * k / 96;
            }
            // Keep a navigable reach in front of the built shore. The
            // reclaimed apron has two wharves at different setbacks.
            const float channel = -580 + 48 * shoulder - 40 * fade(300, 600, std::abs(x));
            h = std::min(h, (channel - z) * .6f);
            const float berth = std::min({x + 405, 105 - x, z + 825, -630 - z});
            const float yard = std::min({x + 275, -85 - x, z + 715, -585 - z});
            const float apron = std::max(berth, yard);
            // Grade the valley behind the harbor instead of cutting a slot
            // through the ridge. Keep both warehouse rows on the bench.
            const float dx = std::max({-405 - x, x - 105, 0.f});
            const float depth = std::max(0.f, -795 - z);
            const float ramp = std::sqrt(depth * depth + dx * dx);
            const float limit = 3.2f + ramp * (.29f + .12f * broad) + fade(0, 200, ramp) * rough * .6f;
            const float front = fade(0, 95, z + 710) * fade(130, 0, dx);
            h = std::min(h, limit - front * std::max(0.f, z + 663) * .7f);
            h = std::max(h, std::min(3.2f, apron + 3.2f));
            // A strait sweeps west beyond the harbor, opening out between
            // the first islands even when the headlands grow towards it.
            if (z > -1700) {
                const float axis = -.43f * z + 18 * broad;
                const float bank = (std::abs(x - axis) - 99 - 24 * shoulder) * .34f;
                h = std::lerp(h, std::min(h, bank), fade(-1700, -1360, z));
            }
        }
        if (z > -800) {
            // Coastal bench and neighboring valleys meet an increasingly
            // broken mainland shore beyond the tram reservation.
            const float side = fade(510, 930, std::abs(x));
            const float coastZ = -207 + side * (170 * broad + 110 * shoulder + 24 * fine - 65);
            // The neighboring slopes back away from the tram bench.
            const float inland = z - coastZ;
            const float belt = fade(55, 545, inland);
            const float upland = 95 + 70 * broad + rough + 28 * relief_noise(seed + 81, u / 233, v / 232);
            const float hills = fade(500, 1800, z + std::abs(x) * .25f);
            float mainland = deck + std::min(0.f, inland * .63f) +
                             belt * (upland + hills * (120 + 88 * relief_noise(seed + 49, u / 850, v / 570)));
            if (std::abs(x) <= 400 && z < -200) mainland = -30;
            if (z >= -200 && radius < 490) {
                const auto edgeSample = district.sample(x, z);
                const auto dx = x - std::clamp(x, -200.f, 200.f), dz = std::max(z - 200, 0.f);
                const float distance = std::sqrt(dx * dx + dz * dz);
                const float rim = edgeSample.height +
                                  (dx * edgeSample.dx + dz * edgeSample.dz) * (1 - fade(0, 39, distance));
                const float reach = 210 + 80 * fade(0, 160, z);
                mainland = std::lerp(std::max(deck, rim), mainland, fade(0, reach, distance));
            }
            h = std::max(h, mainland);
        }
        return h;
    }
};

using Index = unsigned short;
Index vertex(Section& s, Vector3 p, Vector3 n) {
    const auto i = s.positions.size() / 3;
    if (i > 65535) throw std::length_error("Coastal section too large");
    s.positions.insert(s.positions.end(), {p.x, p.y, p.z});
    s.normals.insert(s.normals.end(), {n.x, n.y, n.z});
    return static_cast<Index>(i);
}

// A regular grid with a square hole. Split the triangle abutting the
// finer ring at every fine vertex. No skirts or coincident terrain.
Section ring(const Relief& height, int inner, int outer, int previous, int step) {
    Section mesh;
    const int width = 2 * outer / step + 1;
    const auto count = static_cast<std::size_t>(width * width);
    mesh.positions.reserve(count * 3);
    mesh.normals.reserve(count * 3);
    mesh.indices.reserve(count * 6);
    std::vector<float> grid(count);
    const auto at = [&](int x, int z) {
        return static_cast<std::size_t>((z + outer) / step * width + (x + outer) / step);
    };
    for (int z = -outer; z <= outer; z += step)
        for (int x = -outer; x <= outer; x += step)
            if (std::max(std::abs(x), std::abs(z)) >= inner)
                grid[at(x, z)] = height(static_cast<float>(x), static_cast<float>(z));
    const auto add = [&](int x, int z, bool extra = false) {
        float px = static_cast<float>(x), pz = static_cast<float>(z);
        const int radius = std::max(std::abs(x), std::abs(z));
        const bool seam = radius == inner || radius == outer;
        const int d = radius == inner ? previous : step;
        const auto get = [&](int a, int b) {
            return seam ? height(static_cast<float>(a), static_cast<float>(b)) : grid[at(a, b)];
        };
        const int l = radius == 200 && x == -200 ? x : x - d, r = radius == 200 && x == 200 ? x : x + d;
        const int b = radius == 200 && z == -200 ? z : z - d, t = radius == 200 && z == 200 ? z : z + d;
        const auto n = terrain::Sample{0, (get(r, z) - get(l, z)) / static_cast<float>(r - l),
                                       (get(x, t) - get(x, b)) / static_cast<float>(t - b)}
                           .normal();
        return vertex(mesh, {px, extra ? height(px, pz) : grid[at(x, z)], pz}, n);
    };
    std::vector<Index> ids(count);
    for (int z = -outer; z <= outer; z += step)
        for (int x = -outer; x <= outer; x += step)
            if (std::max(std::abs(x), std::abs(z)) >= inner) ids[at(x, z)] = add(x, z);
    auto triangle = [&](Index a, Index b, Index c) {
        if (std::max({mesh.positions[3 * a + 1], mesh.positions[3 * b + 1], mesh.positions[3 * c + 1]}) >=
            sea)
            mesh.indices.insert(mesh.indices.end(), {a, b, c});
    };
    auto fan = [&](Index tip, int x, int z, int dx, int dz) {
        auto last = ids[at(x, z)];
        for (int j = previous; j < step; j += previous) {
            const auto v = add(x + dx * j, z + dz * j, true);
            triangle(tip, last, v);
            last = v;
        }
        triangle(tip, last, ids[at(x + dx * step, z + dz * step)]);
    };
    for (int z = -outer; z < outer; z += step)
        for (int x = -outer; x < outer; x += step) {
            const bool insideX = x >= -inner && x < inner, insideZ = z >= -inner && z < inner;
            if (insideX && insideZ) continue;
            if (inner == 200 && z == -205 && x >= -400 && x < 400) continue; // replaced by the quay
            const auto a = ids[at(x, z)], b = ids[at(x + step, z)], c = ids[at(x, z + step)],
                       e = ids[at(x + step, z + step)];
            if (x == inner && insideZ)
                fan(b, x, z, 0, 1);
            else if (z == inner && insideX)
                fan(c, x + step, z, -1, 0);
            else
                triangle(a, c, b);
            if (x + step == -inner && insideZ)
                fan(c, x + step, z + step, 0, -1);
            else if (z + step == -inner && insideX)
                fan(b, x, z + step, 1, 0);
            else
                triangle(b, c, e);
        }
    return mesh;
}

// Use a separate, level water sheet. Its per-vertex attributes carry the
// shallows and the distance from the quay, never an animated elevation.
Section sea_surface(const Relief& height) {
    Section mesh;
    std::vector<float> xs{-10500, -4500, -2400, -1500}, zs{-10500, -4500, -2400, -1600};
    for (float x = -960; x <= 960; x += 8) xs.push_back(x);
    for (float z = -1200; z <= -160; z += 8) zs.push_back(z);
    for (auto p : edge) {
        const auto i = std::lower_bound(xs.begin(), xs.end(), p.x);
        if (*i != p.x) xs.insert(i, p.x);
    }
    xs.insert(xs.end(), {1500, 2400, 4500, 10500});
    zs.insert(zs.end(), {0, 800, 4000, 10500});
    for (float z : zs)
        for (float x : xs) {
            const float gap = std::abs(x) <= 400 ? quay(x) - z : 100;
            const float bed = height(x, z);
            const float shoal = std::max(fade(-25, 2, bed), fade(58, 0, gap));
            const auto i = vertex(mesh, {x, sea, z}, {shoal, gap, fade(-38, 10, bed)});
            if (x == xs.front() || z == zs.front()) continue;
            const auto a = static_cast<Index>(i - xs.size() - 1), b = static_cast<Index>(a + 1),
                       c = static_cast<Index>(i - 1);
            mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, i});
        }
    return mesh;
}

struct Port {
    parcels::Batch& batch;
    Seed seed;
    void face(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 color, float kind = 0) {
        auto& s = batch.surface;
        const auto n = Vector3Normalize(Vector3CrossProduct(b - a, c - a));
        auto add = [&](Vector3 p) {
            batch.material.insert(batch.material.end(), {color.x, color.y, color.z, kind});
            return vertex(s, p, n);
        };
        const auto i = add(a), j = add(b), k = add(c);
        s.indices.insert(s.indices.end(), {i, j, k});
        if (c != d) s.indices.insert(s.indices.end(), {i, k, add(d)});
    }

    void waterfront() {
        // Split every back edge at the corresponding field or ring vertex.
        constexpr Vector3 stone{.62f, .60f, .53f}, cap{.84f, .81f, .71f}, wall{.43f, .46f, .45f};
        for (int i = -400; i < 400;) {
            const int next = i >= -200 && i < 200 ? i + 1 : i + 5;
            const float x = static_cast<float>(i), r = static_cast<float>(next);
            const float a = quay(x), b = quay(r);
            const float width = 6.1f;
            face({x, deck, a + width}, {x, deck, -200}, {r, deck, -200}, {r, deck, b + width},
                 {.46f, .48f, .46f}, 1);
            face({x, deck, a + coping}, {x, deck, a + width}, {r, deck, b + width}, {r, deck, b + coping},
                 stone, 2);
            face({x, deck + .2f, a}, {x, deck + .2f, a + coping}, {r, deck + .2f, b + coping},
                 {r, deck + .2f, b}, cap);
            face({r, deck, b + coping}, {r, deck + .2f, b + coping}, {x, deck + .2f, a + coping},
                 {x, deck, a + coping}, wall);
            face({x, -3, a}, {x, deck + .2f, a}, {r, deck + .2f, b}, {r, -3, b}, wall, 3);
            i = next;
        }
        for (float x : {-400.f, 400.f}) {
            const auto a = quay(x);
            const Vector3 p{x, -3, -200}, q{x, deck, -200}, s{x, deck, a}, t{x, -3, a};
            if (x < 0)
                face(p, q, s, t, wall);
            else
                face(t, s, q, p, wall);
        }
    }

    // Lower edges extend into the flat reclaimed bench. Change spans and
    // roof profiles by use. Leave the two water-facing yards open.
    void block(float x, float z, float w, float d, float y, float h, Vector3 siding, Vector3 roof,
               float rise = 0) {
        const Vector3 a{x, y, z}, b{x + w, y, z}, c{x + w, y, z + d}, e{x, y, z + d}, up{0, h, 0};
        face(a, a + up, b + up, b, siding);
        face(b, b + up, c + up, c, siding);
        face(c, c + up, e + up, e, siding);
        face(e, e + up, a + up, a, siding);
        if (rise == 0)
            face(a + up, e + up, c + up, b + up, roof);
        else {
            const Vector3 f{x + w * .5f, y + h + rise, z}, g{f.x, f.y, z + d};
            face(a + up, f, b + up, b + up, siding);
            face(c + up, g, e + up, e + up, siding);
            face(a + up, e + up, g, f, roof);
            face(f, g, c + up, b + up, roof);
        }
    }
    void settlement() {
        constexpr Vector3 pale{.88f, .84f, .72f}, slates{.25f, .31f, .36f}, grey{.52f, .58f, .61f},
            rust{.68f, .27f, .15f}, concrete{.51f, .53f, .52f};
        for (float x : {-271.f, -248.f, -225.f, -172.f, -149.f, -126.f})
            block(x, -663, 21, 55, 2, 11 + 5 * streets::variation(seed, {x, 1}), pale,
                  x < -180 ? grey : slates, 3);
        block(-204, -684, 14, 48, 2, 22, grey, slates);
        block(-201, -678, 6, 6, 24, 18, rust, pale);
        block(-201, -678, 6, 6, 42, 6, pale, slates);
        for (float z : {-691.f, -717.f, -743.f, -770.f}) {
            for (float x = -378; x < 78; x += 16) {
                const auto u = streets::variation(seed + 15, {x, z});
                if ((x > -310 && x < -102 && z > -730) || u < .12f) continue;
                float h = 7 + u * 10;
                if (x > -50 && z < -716 && u > .77f) h += 15;
                block(x, z, 9 + 6 * streets::variation(seed + 16, {x, z}), 14 + 7 * u, 2, h,
                      u > .6f   ? pale
                      : u > .4f ? grey
                                : Vector3{.74f, .65f, .53f},
                      u > .8f ? grey : slates, u < .57f ? 2 : 0);
            }
        }
        for (float side : {-1.f, 1.f}) {
            for (float x = 211; x <= 387; x += 17) {
                float u = streets::variation(seed, {x, side});
                if (u > .3f)
                    block(side * x - 6, -162, 12, 10, 1, 7 + 12 * u, u > .5f ? pale : grey, slates,
                          u > .7f ? 1.8f : 0);
                if (u < .65f) block(side * x - 6, -196, 13, 12, 1, 6 + 10 * u, pale, slates, 1);
            }
            for (float x = 252; x < 349; x += 26)
                block(side * x - 12, -214, 24, 12, 1, 7 + 3 * streets::variation(seed, {x, side}), grey,
                      slates, 2);
        }
        // Detached breakwater, with a high return and a low tidal skirt.
        block(205, -297, 108, 7, -4, 6, concrete, pale);
        block(205, -290, 7, 24, -4, 6, concrete, pale);
        block(207, -295, 3, 3, 2, 6, rust, pale);
    }
};

} // namespace

// Walkable rays out of the protected terrace. Avoid every site along the
// approach and rank clear ground by sampled openings across the channel.
Vector2 viewpoint(const terrain::Field& field, const buildings::Layout* layout) {
    const auto& terrace = terrain::coast.terraces.front();
    const auto* plan = field.development();
    auto best = terrace.center - Vector2{0, terrace.radius};
    if (!layout) return best;
    int score = -1;
    for (float drop : {12.f, 17.f, 21.f})
        for (float offset : {0.f, 8.f, -8.f, 12.f}) {
            const auto start = terrace.center + Vector2{offset, -drop};
            bool clear = true;
            for (int i = 1; i <= 48 && clear; i++) {
                const auto p = Vector2Lerp(terrace.center, start, static_cast<float>(i) / 48);
                for (auto id : plan->near(p)) {
                    const auto& s = plan->sites[id];
                    const auto q = s.local(p);
                    if (std::abs(q.x) < s.width / 2 + .5f && q.y > -.5f && q.y < s.rear(q.x) + .5f)
                        clear = false;
                }
            }
            if (!clear) continue;
            const float eye = field.ground(start.x, start.y) + tuning::eye;
            int visible = 0;
            for (float x = -200; x <= 200; x += 20) {
                const Vector2 end{x, -420};
                bool open = true;
                for (int j = 1; j < 400; j++) {
                    const float t = static_cast<float>(j) / 400;
                    const auto p = Vector2Lerp(start, end, t);
                    if (p.y < -200) break;
                    float top = field.ground(p.x, p.y);
                    if (auto s = plan->platform(p)) {
                        const auto& b =
                            layout->lots[static_cast<std::size_t>(s - plan->sites.data())];
                        if (!b.view_gap) top = std::max(top, s->level + b.height());
                    }
                    if (top > eye * (1 - t)) {
                        open = false;
                        break;
                    }
                }
                visible += open;
            }
            if (visible >= score) {
                score = visible;
                best = start;
            }
        }
    return best;
}

Vector2 approaches(const parcels::Plan* plan) {
    Vector2 result{-86, 97};
    if (!plan) return result;
    // Maximize clearance to the projected shop row, with a weak preference
    // for a crossing near the valley on each half of the avenue.
    for (float* target : {&result.x, &result.y}) {
        float score = -1e6f, choice = std::copysign(199.f, *target);
        for (float i = 32; i <= 198; i += .5f) {
            float x = std::copysign(i, *target);
            float room = 6;
            for (const auto& site : plan->sites) {
                if (site.origin.y > -157) continue;
                const parcels::Bounds bounds(site.shape());
                if (bounds.low.y > -180) continue;
                room = std::min(room, std::max(bounds.low.x - x, x - bounds.high.x));
            }
            if (room < 1.5f) continue;
            const float turn = std::abs(quay(x + 2) - quay(x - 2));
            const float candidate = room - .016f * std::abs(x - *target) - std::min(2.f, .18f * turn);
            if (candidate > score) {
                score = candidate;
                choice = x;
            }
        }
        *target = choice;
    }
    return result;
}

Region generate(const terrain::Field& district, terrain::Seed seed) {
    const auto g = district.grid();
    if (g.nx != 400 || g.nz != 400 || g.spacing != 1)
        throw std::invalid_argument("Coast needs the district grid");
    const Relief relief{district, seed};
    Region region;
    region.land.push_back(ring(relief, 200, 600, 1, 5));
    region.land.push_back(ring(relief, 600, 1500, 5, 15));
    region.land.push_back(ring(relief, 1500, 3300, 15, 30));
    region.land.push_back(ring(relief, 3300, 6600, 30, 60));
    region.water = sea_surface(relief);
    region.lookout =
        district.architecture() ? district.architecture()->lookout : viewpoint(district, nullptr);
    region.approaches =
        district.architecture() ? district.architecture()->approaches : approaches(district.development());
    Port port{region.port, seed};
    port.waterfront();
    port.settlement();
    return region;
}
} // namespace coast

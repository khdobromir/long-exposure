#include "vegetation.hpp"

namespace vegetation {
namespace {
using roads::Id;
constexpr Vector3 up{0, 1, 0};

struct Sequence {
    unsigned state;
    float next() {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216;
    }
    float range(float a, float b) { return std::lerp(a, b, next()); }
};
Vector3 axis(float angle) {
    return {std::cos(angle), 0, std::sin(angle)};
}
unsigned char byte(float v) {
    return static_cast<unsigned char>(std::clamp(v, 0.f, 255.f));
}
Color tint(Color c, float k) {
    return {byte(c.r * k), byte(c.g * k), byte(c.b * k), c.a};
}

// Colour has a separate channel from branching. The alpha byte selects
// solid, leaf, flower, bark and seasonal leaf classes in the vegetation material.
Color summer(const Plant& p) {
    const auto key = static_cast<unsigned>(p.id >> 32);
    const float warm = .42f + .48f * terrain::noise(key + 121, p.base.x / 37, p.base.y / 37) +
                       .28f * streets::variation(key + 122, p.base);
    const bool light = warm > .60f;
    const auto color = [&]() -> Color {
        switch (p.kind) {
        case Kind::pine:
            return light ? Color{77, 126, 69, tag(Finish::evergreen_leaf)}
                         : Color{45, 98, 72, tag(Finish::evergreen_leaf)};
        case Kind::spire:
            return light ? Color{74, 116, 52, tag(Finish::evergreen_leaf)}
                         : Color{45, 93, 65, tag(Finish::evergreen_leaf)};
        case Kind::deciduous:
            return light ? Color{134, 169, 71, tag(Finish::autumn_leaf)}
                         : Color{101, 157, 65, tag(Finish::autumn_leaf)};
        case Kind::broadleaf:
            return light ? Color{92, 139, 63, tag(Finish::evergreen_leaf)}
                         : Color{64, 123, 74, tag(Finish::evergreen_leaf)};
        case Kind::herb:
            return light ? Color{157, 166, 76, 0} : Color{98, 136, 51, 0};
        case Kind::hedge:
            return light ? Color{98, 148, 48, 1} : Color{52, 107, 53, 1};
        default:
            return light ? Color{124, 153, 67, 1} : Color{77, 138, 63, 1};
        }
    };
    Color c = color();
    if ((p.kind == Kind::shrub || p.kind == Kind::pot) && streets::variation(key + 125, p.base) < .15f)
        c.a = 2;
    return tint(c, .81f + .25f * warm);
}

struct Builder {
    std::vector<buildings::Batch> batches;
    Plant current{};
    Id capacity{65536};
    int start(int count) {
        if (batches.empty() || batches.back().colors.size() + static_cast<Id>(count) > 65536) {
            auto& b = batches.emplace_back();
            b.surface.positions.reserve(capacity * 3);
            b.surface.normals.reserve(capacity * 3);
            b.surface.indices.reserve(capacity * 4);
            b.colors.reserve(capacity);
            b.uv.reserve(capacity * 2);
        }
        return static_cast<int>(batches.back().colors.size());
    }
    void vertex(Vector3 p, Vector3 n, Color c, float u = 0, float v = 0) {
        if (current.spread > 0 && c.a != 3) {
            const auto offset = Vector2{p.x, p.z} - current.base;
            const auto limit = current.spread;
            if (Vector2LengthSqr(offset) > limit * limit) {
                const auto q = current.base + Vector2Normalize(offset) * limit;
                p.x = q.x;
                p.z = q.y;
            }
        }
        auto& b = batches.back();
        for (float f : {p.x, p.y, p.z})
            b.surface.positions.push_back(f);
        for (float f : {n.x, n.y, n.z})
            b.surface.normals.push_back(f);
        b.colors.push_back(c);
        b.uv.push_back(u);
        b.uv.push_back(v);
    }
    void tri(int i, int j, int k) {
        auto& indices = batches.back().surface.indices;
        for (int v : {i, j, k})
            indices.push_back(static_cast<unsigned short>(v));
    }
    // Shared rings keep the bark continuous at bends. The two-sided material
    // also lets a twig disappear into a spray without a separate end cap.
    struct Joint {
        Vector3 p;
        float radius;
    };
    void limb(std::initializer_list<Joint> joints, Color c, int sides = 4) {
        const auto count = static_cast<int>(joints.size());
        const int base = start(sides * count);
        const auto* j = joints.begin();
        const auto d = Vector3Normalize(j[count - 1].p - j[0].p);
        const auto x = Vector3Normalize(Vector3Perpendicular(d)), y = Vector3CrossProduct(d, x);
        for (int k = 0; k < sides; ++k) {
            const float a = 2 * PI * static_cast<float>(k) / static_cast<float>(sides);
            const auto n = x * std::cos(a) + y * std::sin(a);
            for (int i = 0; i < count; ++i) {
                const auto offset = n * j[i].radius;
                // Bark needs no texture coordinates. Keep the ring offset separate from crown spread.
                vertex(c.a == 3 ? j[i].p + up * offset.y : j[i].p + offset, n, c, offset.x, offset.z);
                if (!i) continue;
                int v = base + count * k + i, w = base + count * ((k + 1) % sides) + i;
                tri(v - 1, w - 1, w);
                tri(v - 1, w, v);
            }
        }
    }
    // Fold each spray around its attachment. Normals follow the lobe
    // and its exposure to the sky, independent of triangle winding.
    void spray(Vector3 p, Vector3 x, Vector3 y, Vector3 fold, Color c) {
        const int k = start(5);
        vertex(p + fold, up, c, .5f, .5f);
        const auto nx = Vector3Normalize(x), ny = Vector3Normalize(y);
        for (int i = 0; i < 4; i++) {
            const float a = i == 1 || i == 2 ? 1.f : -1.f, b = i >= 2 ? 1.f : -1.f;
            const auto n = Vector3Normalize(nx * a + ny * b + up * .27f);
            vertex(p + x * a + y * b, n, tint(c, .87f + .22f * n.y), (a + 1) * .5f, (b + 1) * .5f);
            tri(k, k + 1 + i, k + 1 + (i + 1) % 4);
        }
    }
    void tuft(Vector3 p, float width, float depth, Color c, Sequence& seq, int count) {
        const float turn = seq.next() * PI;
        for (int i = 0; i < count; i++) {
            auto side = axis(turn + static_cast<float>(i) * 2.39996f);
            auto out = Vector3CrossProduct(side, up);
            float slope = i == 0 ? .16f : seq.range(.77f, 1.08f);
            const auto ink = tint(c, seq.range(.79f, 1.12f));
            const float offset = i == 0 ? .08f : .26f;
            spray(p + out * (width * offset), side * (width * seq.range(.83f, 1.f)),
                  out * (width * (i == 0 ? .87f : .21f)) + up * (slope * depth),
                  up * (depth * .23f) + out * (width * .32f), ink);
        }
    }
    void tree(const Plant& p, Vector3 root, Color leaf, Sequence& seq) {
        const float h = p.height, r = p.spread, t = p.radius();
        const bool pine = p.kind == Kind::pine, fan = p.kind == Kind::deciduous, tall = p.kind == Kind::spire;
        const Color bark = tint(pine ? Color{117, 81, 62, 3} : Color{104, 86, 71, 3}, seq.range(.72f, 1.12f));
        const float drift = r * seq.range(.04f, .16f);
        const auto lean = axis(seq.next() * 2 * PI) * drift;
        const auto curve = Vector3CrossProduct(lean, up) * (tall ? .12f : .48f);
        const auto fork = root + up * (h * seq.range(.24f, .37f)) + lean * .18f - curve * .36f;
        const auto bend = root + up * (h * .57f) + lean * .46f + curve;
        const auto tip = root + up * (h * .86f) + lean;
        limb({{root - up * (t * 1.6f), 1.46f * t},
              {root + up * (t * 1.45f), t},
              {fork, t * .82f},
              {bend, t * .53f},
              {tip, t * .14f}},
             bark, 7);
        const int count = (tall ? 9 : pine ? 6 : fan ? 7 : 8) + static_cast<int>(seq.next() * 3);
        const float turn = seq.next() * PI * 2;
        for (int i = 0; i < count; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(count - 1);
            const auto out = axis(turn + static_cast<float>(i) * 2.4f + seq.range(-.32f, .32f));
            const auto side = Vector3CrossProduct(out, up);
            const float v = tall || pine ? u * .91f : u * .54f;
            const auto a = v < .5f ? Vector3Lerp(fork, bend, 2 * v) : Vector3Lerp(bend, tip, 2 * v - 1);
            const float level = std::lerp(tall   ? .34f
                                          : pine ? .42f
                                          : fan  ? .51f
                                                 : .49f,
                                          .85f, u) +
                                seq.range(-.049f, .049f);
            const float reach = (tall ? 1 - .74f * u : 1 - .48f * u * u) * seq.range(.49f, .68f);
            const auto end = root + out * (r * reach) + up * (h * level) + lean * .54f;
            const float lift = h * seq.range(-.047f, .045f);
            const auto elbow = Vector3Lerp(a, end, .49f) + side * (r * seq.range(-.1f, .1f)) + up * lift;
            const float size = t * (tall ? .26f : .51f) * (1 - u * .61f);
            limb({{a, size}, {elbow, size * .66f}, {end, size * .15f}}, bark);
            const float width = r * seq.range(.30f, .39f) * (tall ? 1 - .61f * u : 1.f);
            const float depth = h * (pine ? .069f : tall ? .107f : fan ? .134f : .156f);
            const auto branch = tint(leaf, seq.range(.69f, .93f) + .23f * u);
            tuft(end, width * 1.11f, depth, branch, seq, 3);
            if (!tall && i % 2 == 0) {
                const auto second = elbow + side * (width * seq.range(.51f, .82f)) + up * (depth * .56f);
                limb({{elbow, size * .45f}, {second, size * .1f}}, bark, 3);
                tuft(second, width * .71f, depth * .72f, tint(branch, .88f), seq, 2);
            }
        }
        tuft(tip, r * (tall ? .19f : .31f), h * .12f, tint(leaf, 1.13f), seq, 3);
    }
    void plant(const Plant& p) {
        current = p;
        Sequence seq{static_cast<unsigned>(p.id) ^ static_cast<unsigned>(p.id >> 32)};
        const auto leaf = p.kind == Kind::pot || p.kind == Kind::herb ? summer(p) : Color{180, 180, 180, 1};
        auto root = Vector3{p.base.x, p.ground, p.base.y};
        float h = p.height, w = p.spread;
        if (p.tree()) return tree(p, root, leaf, seq);
        if (p.kind == Kind::herb) {
            if (seq.next() < .5f) {
                auto c = leaf;
                c.a = 1;
                tuft(root + up * (.28f * h), w, h * .5f, c, seq, 3);
                return;
            }
            const int k = start(21);
            for (int i = 0; i < 7; ++i) {
                const auto d = axis(seq.next() * 2 * PI);
                const auto cross = Vector3CrossProduct(d, up) * (w * seq.range(.08f, .17f));
                const auto foot = root + d * (w * .18f) - up * .041f;
                vertex(foot - cross, d, tint(leaf, .52f));
                vertex(foot + cross, d, tint(leaf, .52f));
                const float length = h * seq.range(.53f, 1.f);
                vertex(root + d * (seq.range(.25f, .94f) * w) + up * length, up, leaf);
                tri(k + 3 * i, k + 3 * i + 1, k + 3 * i + 2);
            }
            return;
        }
        if (p.kind == Kind::pot) {
            const float r = w * .65f;
            auto edge = root + up * (h * .43f);
            limb({{root - up * .015f, r * .69f},
                  {edge - up * .04f, r * .90f},
                  {edge - up * .035f, r},
                  {edge, r}},
                 seq.next() < .6f ? Color{188, 105, 73, 0} : Color{165, 167, 151, 0}, 9);
            root = edge;
            h *= .57f;
        }
        if (p.kind != Kind::pot) {
            const auto stalk = std::min(w * .067f, .036f);
            limb({{root - up * .09f, stalk}, {root + up * (.41f * h), stalk * .43f}}, Color{77, 66, 48, 3},
                 3);
        }
        if (p.kind == Kind::hedge) {
            tuft(root + up * (.35f * h), w, h * .52f, tint(leaf, .77f), seq, 4);
            tuft(root + up * (.74f * h), w, h * .29f, leaf, seq, 4);
        } else
            tuft(root + up * (.41f * h), w * .92f, h * .57f, leaf, seq, 4);
    }
    // Bake a small set of branch skeletons once. Stamping them into the
    // normal district batches keeps the render path free of instance state.
    void stamp(const Plant& p) {
        if (p.kind >= Kind::pot) {
            plant(p);
            return;
        }
        constexpr unsigned variants = 32;
        static const auto models = [] {
            std::array<std::array<buildings::Batch, variants>, static_cast<Id>(Kind::pot)> set;
            unsigned key = 371;
            for (Id i = 0; i < set.size(); ++i) {
                const auto kind = static_cast<Kind>(i);
                const float width = kind == Kind::spire ? .21f : kind == Kind::shrub ? .89f : .36f;
                for (auto& model : set[i]) {
                    Builder shapes;
                    shapes.capacity = kind >= Kind::shrub ? 48 : 512;
                    shapes.plant({key += 2654435761u, {}, 0, 1, width, kind});
                    model = std::move(shapes.batches.front());
                    auto& m = model.surface;
                    for (Id j = 0; j < model.colors.size(); ++j) {
                        m.positions[j * 3] /= width;
                        m.positions[j * 3 + 2] /= width;
                        m.normals[j * 3 + 1] /= width;
                    }
                }
            }
            return set;
        }();
        Sequence seq{static_cast<unsigned>(p.id) ^ static_cast<unsigned>(p.id >> 32)};
        const auto& model = models[static_cast<Id>(p.kind)][static_cast<unsigned>(seq.next() * variants)];
        const auto spin = axis(seq.next() * 2 * PI);
        const auto leaf = summer(p);
        const auto first = static_cast<Id>(start(static_cast<int>(model.colors.size())));
        auto& b = batches.back();
        const auto& m = model.surface;
        auto& out = b.surface;
        const auto n = first + model.colors.size();
        b.colors.resize(n);
        b.uv.insert(b.uv.end(), model.uv.begin(), model.uv.end());
        out.positions.resize(n * 3);
        out.normals.resize(n * 3);
        const auto offset = out.indices.size();
        out.indices.resize(offset + m.indices.size());
        for (Id j = 0; j < m.indices.size(); j++)
            out.indices[offset + j] = static_cast<unsigned short>(first + m.indices[j]);
        const float aspect = p.spread / p.height;
        for (Id j = 0; j < model.colors.size(); j++) {
            const auto c = model.colors[j];
            const auto i = j * 3, k = (j + first) * 3;
            float x = p.spread * m.positions[i], z = p.spread * m.positions[i + 2];
            if (c.a == 3) {
                x += p.height * model.uv[j * 2];
                z += p.height * model.uv[j * 2 + 1];
            }
            out.positions[k] = p.base.x + spin.x * x - spin.z * z;
            out.positions[k + 1] = p.ground + p.height * m.positions[i + 1];
            out.positions[k + 2] = p.base.y + spin.z * x + spin.x * z;
            out.normals[k] = spin.x * m.normals[i] - spin.z * m.normals[i + 2];
            out.normals[k + 1] = aspect * m.normals[i + 1];
            out.normals[k + 2] = spin.z * m.normals[i] + spin.x * m.normals[i + 2];
            b.colors[first + j] = c.a == 3 ? c : tint(leaf, c.r / 180.f);
        }
    }
};
} // namespace

std::vector<buildings::Batch> mesh(std::span<const Plant> plants) {
    Builder result;
    result.capacity = std::min<Id>(65536, 512 * plants.size());
    for (const auto& p : plants)
        result.stamp(p);
    return std::move(result.batches);
}

// A small original branch mask. Draw from the interior outward, leaving
// holes between the outer shoots. Red holds coverage, green leaf light.
std::vector<Color> leaves() {
    std::vector<Color> pixels(resolution * resolution, Color{0, 155, 0, 255});
    Sequence random{1367};
    const auto brush = [&](Vector2 p, Vector2 d, float length, float width, Color ink) {
        const int radius = static_cast<int>(length) + 1;
        const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
        for (int j = std::max(y - radius, 1); j <= std::min(resolution - 2, y + radius); ++j)
            for (int i = std::max(x - radius, 1); i <= std::min(resolution - 2, x + radius); ++i) {
                const Vector2 v{static_cast<float>(i) - p.x, static_cast<float>(j) - p.y};
                const auto a = Vector2DotProduct(d, v) / length, b = (d.x * v.y - d.y * v.x) / width;
                if (a * a + b * b < 1) pixels[static_cast<Id>(j * resolution + i)] = ink;
            }
    };
    constexpr Vector2 center{128, 128};
    for (int i = 0; i < 29; ++i) {
        const float angle = static_cast<float>(i) * 2.4f + random.range(-.16f, .16f);
        const Vector2 d{std::cos(angle), std::sin(angle)};
        const auto side = Vector2{-d.y, d.x};
        const float run = random.range(69, 112);
        brush(center + d * (run * .5f), d, run * .51f, 1.3f, {255, 85, 0, 255});
        for (int j = 0; j < 6; ++j) {
            const auto origin = center + d * (run * (.12f + .16f * static_cast<float>(j)));
            const auto shift = side * random.range(-17, 17);
            const float light = random.range(105, 180) + 6 * static_cast<float>(j);
            for (int k = 0; k < 9; k++) {
                const float f = random.next();
                const auto direction = Vector2Normalize(d + side * random.range(-2, 2));
                const auto p = origin + shift * f + direction * random.range(1, 15);
                const auto accent = random.next() < .028f ? 255 : 0;
                const Color ink{255, byte(light + random.range(-31, 34)), static_cast<unsigned char>(accent),
                                255};
                const float width = random.range(1.7f, 3.4f);
                brush(p, direction, random.range(3.6f, 7.6f), width, ink);
            }
        }
    }
    return pixels;
}

std::vector<buildings::Batch> woodland(std::span<const terrain::Section> land, terrain::Seed seed) {
    Builder result;
    // Use existing regional samples as anchors. Skip the bench, the
    // settlement and the seam with the playable streets.
    for (const auto& ring : land) {
        for (Id i = 0; i < ring.positions.size(); i += 3) {
            Vector3 p{ring.positions[i], ring.positions[i + 1], ring.positions[i + 2]};
            const float d = std::max(std::abs(p.x), std::abs(p.z));
            if (d < 210 || d > 2700 || p.y < 8 || ring.normals[i + 1] < .69f ||
                (std::abs(p.x) < 520 && p.z < -113 && p.z > -320))
                continue;
            const auto q = Vector2{p.x, p.z};
            const float chance = streets::variation(seed + 412, q);
            const float fringe = std::clamp((355 - d) / 145, 0.f, 1.f);
            const float density = d < 600 ? .12f + .09f * fringe : d <= 1500 ? .27f : .15f;
            if (chance > std::min(.38f, density + .17f)) continue;
            const float cover = terrain::noise(seed + 215, p.x * .018f, p.z * .018f);
            if (chance > density + cover * .17f) continue;
            Sequence seq{seed ^ static_cast<unsigned>(i) * 417173u};
            // The same anchor and spray geometry; a deterministic minority of
            // regional crowns are deciduous rather than every hillside turning.
            const auto finish = streets::variation(seed + 413, q) < .29f
                ? Finish::autumn_leaf : Finish::evergreen_leaf;
            const auto c = tint(Color{52, 95, 52, tag(finish)}, 1 + .26f * cover + seq.range(-.17f, .16f));
            const float w = seq.range(4, 8) * (d > 600 ? 1.3f : 1.f - .39f * fringe);
            const float h = seq.range(4.7f, 9.f);
            const auto dir = axis(seq.next() * PI);
            for (auto side : {dir, Vector3CrossProduct(dir, up)}) {
                result.spray(p, side * w, up * h, up * h * .24f + Vector3CrossProduct(side, up) * (w * .26f),
                             c);
            }
        }
    }
    return std::move(result.batches);
}

std::vector<unsigned char> shade(std::span<const Plant> plants, terrain::Grid grid) {
    std::vector<unsigned char> mask(static_cast<Id>(grid.nx * grid.nz));
    for (auto& p : plants) {
        if (p.kind == Kind::herb) continue;
        const auto center = p.base + Vector2{grid.half_x() - .5f, grid.half_z() - .5f};
        const float r = std::max(1.05f, p.spread * 1.35f);
        const int reach = static_cast<int>(r + 1);
        for (int z = std::max(0, static_cast<int>(center.y) - reach);
             z <= std::min(grid.nz - 1, static_cast<int>(center.y) + reach); z++)
            for (int x = std::max(0, static_cast<int>(center.x) - reach);
                 x <= std::min(grid.nx - 1, static_cast<int>(center.x) + reach); x++) {
                const float d = Vector2DistanceSqr(center, {static_cast<float>(x), static_cast<float>(z)});
                const float v = std::max(0.f, 1 - d / (r * r));
                auto& value = mask[static_cast<Id>(z * grid.nx + x)];
                value = std::max(value, byte((p.tree() ? 186 : 117) * v * v + 74 / (1 + d * 3)));
            }
    }
    return mask;
}
} // namespace vegetation

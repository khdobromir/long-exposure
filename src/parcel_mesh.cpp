#include "parcel_mesh.hpp"

namespace parcels {
namespace {
struct Vertex {
    Vector3 point, normal;
};

terrain::Section& room(std::vector<terrain::Section>& parts, Id vertices) {
    if (parts.empty() || parts.back().positions.size() / 3 + vertices > 65536) parts.emplace_back();
    return parts.back();
}

unsigned short add(terrain::Section& mesh, Vertex v) {
    const auto index = static_cast<unsigned short>(mesh.positions.size() / 3);
    const auto [p, n] = v;
    mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
    mesh.normals.insert(mesh.normals.end(), {n.x, n.y, n.z});
    return index;
}

// A partially covered triangle keeps its plane and interpolated lighting.
// Each outside piece still has to clear any other platform in this cell.
void trim(std::span<const Vertex> polygon, std::span<const Id> nearby, const Plan& plan,
          std::vector<terrain::Section>& patches) {
    if (polygon.size() < 3) return;
    while (!nearby.empty()) {
        const auto& site = plan.sites[nearby.front()];
        nearby = nearby.subspan(1);
        const auto probe = site.local({polygon.front().point.x, polygon.front().point.z});
        if (std::abs(probe.x) > site.width / 2 + 1.1f || probe.y < -1.1f ||
            probe.y > site.depth + std::abs(site.skew) + 1.1f)
            continue;
        std::vector<Vertex> inside(polygon.begin(), polygon.end()), outside, remain;
        for (int edge = 0; edge < 4; ++edge) {
            const auto distance = [&](Vertex v) {
                auto [x, z] = site.local({v.point.x, v.point.z});
                if (edge == 0) return z - Site::strip;
                if (edge == 1) return site.width / 2 - Site::strip - x;
                if (edge == 2) return site.rear(x) - Site::strip - z;
                return site.width / 2 - Site::strip + x;
            };
            remain.clear();
            outside.clear();
            auto prev = inside.back();
            float a = distance(prev);
            for (auto curr : inside) {
                float b = distance(curr);
                if ((a < 0) != (b < 0)) {
                    float f = a / (a - b);
                    Vertex hit{Vector3Lerp(prev.point, curr.point, f),
                               Vector3Lerp(prev.normal, curr.normal, f)};
                    remain.push_back(hit);
                    outside.push_back(hit);
                }
                (b < 0 ? outside : remain).push_back(curr);
                prev = curr;
                a = b;
            }
            trim(outside, nearby, plan, patches);
            if (remain.size() < 3) return;
            inside.swap(remain);
        }
        return;
    }
    auto& out = room(patches, polygon.size());
    const auto first = add(out, polygon[0]);
    auto last = add(out, polygon[1]);
    for (Id i = 2; i < polygon.size(); i++) {
        const auto next = add(out, polygon[i]);
        out.indices.insert(out.indices.end(), {first, last, next});
        last = next;
    }
}

void excavate(terrain::Section& part, const Plan& plan, std::vector<terrain::Section>& patches) {
    const auto read = [](const std::vector<float>& data, Id i) {
        return Vector3{data[i * 3], data[i * 3 + 1], data[i * 3 + 2]};
    };
    auto& indices = part.indices;
    Id kept = 0;
    for (Id i = 0; i < indices.size(); i += 3) {
        std::array<Vertex, 3> tri;
        for (Id j = 0; j < 3; j++) {
            auto k = indices[i + j];
            tri[j] = {read(part.positions, k), read(part.normals, k)};
        }
        const auto a = tri[0].point;
        const Vector2 p{a.x, a.z};
        std::span<const Id> nearby = plan.near(p);
        bool hit = false;
        for (Id k = 0; k < nearby.size(); ++k) {
            const auto& s = plan.sites[nearby[k]];
            auto [x, z] = s.local(p);
            if (std::abs(x) > s.width / 2 + 1.1f || z < -1.1f || z > s.depth + std::abs(s.skew) + 1.1f)
                continue;
            int common = 15, any = 0;
            for (auto v : tri) {
                auto local = s.local({v.point.x, v.point.z});
                const auto w = s.width / 2 - Site::strip;
                const int code = (local.x < -w ? 1 : 0) | (local.x > w ? 2 : 0) |
                                 (local.y < Site::strip ? 4 : 0) |
                                 (local.y > s.rear(local.x) - Site::strip ? 8 : 0);
                common &= code;
                any |= code;
            }
            if (common) continue;
            if (any) trim(tri, nearby.subspan(k), plan, patches);
            hit = true;
            break;
        }
        if (!hit)
            for (Id j = 0; j < 3; j++)
                indices[kept++] = indices[i + j];
    }
    indices.resize(kept);
}

Vector3 point(Vector2 p, float h) {
    return {p.x, h, p.y};
}

struct Painter {
    std::vector<Batch>& batches;
    float variation, change;
    const Site& site;

    void face(std::array<Vector3, 4> points, float kind, float exposure = 0) {
        if (batches.empty() || batches.back().surface.positions.size() / 3 > 65532) batches.emplace_back();
        auto& batch = batches.back();
        auto& mesh = batch.surface;
        auto n = Vector3Normalize(Vector3CrossProduct(points[2] - points[0], points[3] - points[1]));
        const auto top = std::max({points[0].y, points[1].y, points[2].y, points[3].y});
        std::array<unsigned short, 4> ids;
        for (Id i = 0; i < 4; i++) {
            ids[i] = add(mesh, {points[i], n});
            float offset = top - points[i].y;
            if (kind < 4) {
                const auto p = site.local({points[i].x, points[i].z});
                offset = site.use <= Use::mixed ? site.width / 2 - Site::strip - p.x
                                                : (p.x - site.gate.x) / site.gate.width;
            }
            batch.material.insert(batch.material.end(),
                                  {kind, variation, kind == 4 ? exposure : change, offset});
        }
        if (points[0] != points[1]) mesh.indices.insert(mesh.indices.end(), {ids[0], ids[1], ids[2]});
        if (points[2] != points[3]) mesh.indices.insert(mesh.indices.end(), {ids[0], ids[2], ids[3]});
    }

    void top(const Quad& q, float front, float rear, float kind) {
        face({point(q[0], front), point(q[3], rear), point(q[2], rear), point(q[1], front)}, kind);
    }
    void wall(Wall w, float kind) {
        face({point(w.a, w.outside_a), point(w.a, w.inside_a), point(w.b, w.inside_b),
              point(w.b, w.outside_b)},
             kind, w.exposure());
    }
};

void build_site(const Site& s, Meshes& meshes, std::span<const Wall> walls) {
    auto variation = streets::variation(317, s.origin);
    Painter yard{meshes.terraces, variation, (s.fill - s.cut) / (s.width * s.depth), s};
    const float kind = static_cast<float>(s.use);
    const auto q = s.shape(Site::strip);
    const auto g = s.gate;
    const float l = g.x - g.width / 2, r = g.x + g.width / 2;
    auto front = [&](float x) { return s.at(x, Site::strip); };
    auto rear = [&](float x) { return s.at(x, s.rear(x) - Site::strip); };
    yard.top({q[0], front(l), rear(l), q[3]}, s.level, s.level, kind);
    yard.top({front(r), q[1], q[2], rear(r)}, s.level, s.level, kind);
    auto path = [&](float x, float t) { return s.at(x, Site::strip + t * g.run); };
    yard.top({path(l, 1), path(r, 1), rear(r), rear(l)}, s.level, s.level, kind);
    for (int i = 0; i <= g.steps; ++i) {
        auto [a, b, y, z] = s.tread(i);
        yard.top({path(l, a), path(r, a), path(r, b), path(l, b)}, y, z, 5);
        if (i < g.steps) {
            auto next = s.tread(i + 1);
            yard.wall({path(l, b), path(r, b), z, z, next.y, next.y}, 5);
        }
    }

    for (Id i = 0; i < s.wall_count; ++i)
        yard.wall(walls[s.first_wall + i], 4);

    Painter proxy{meshes.proxies, variation, 0, s};
    float high = s.level + preview_height(s);
    proxy.top(s.footprint, high, high, kind + 6);
    for (Id i = 0; i < 4; i++)
        proxy.wall({s.footprint[i], s.footprint[(i + 1) % 4], s.level, s.level, high, high}, kind + 6);
}
} // namespace

float preview_height(const Site& s) {
    const auto v = streets::variation(131, s.origin);
    if (s.use == Use::mixed) return v > .35f ? 14.f : 10.f;
    if (s.use == Use::shop) return v > .65f ? 9.f : 6.5f;
    return v > (s.use == Use::house ? .25f : .54f) ? 6.f : 3.4f;
}

Meshes build_meshes(const Plan& plan, std::vector<terrain::Section>& terrain,
                    std::span<roads::RoadMesh> roads) {
    Meshes meshes;
    std::vector<terrain::Section> patches;
    for (auto& section : terrain)
        excavate(section, plan, patches);
    for (auto& road : roads)
        excavate(road.surface, plan, patches);
    for (auto& patch : patches)
        terrain.push_back(std::move(patch));
    for (auto& s : plan.sites)
        build_site(s, meshes, plan.walls);
    for (auto& cell : plan.map.cells)
        meshes.mask.push_back(
            {static_cast<unsigned char>(cell.kind), static_cast<unsigned char>(cell.region % 251), 0, 255});
    // Paint the walk from pavement to gate on the original triangles.
    const auto grid = plan.map.grid;
    for (const auto& site : plan.sites) {
        const bool apron = site.use <= Use::mixed && !site.gate.steps && site.peak < .36f;
        // Carry the level shop apron down the gaps between neighbouring
        // pads to the quay. Keep sloping private approaches at their gate.
        const float shore = site.origin.y + grid.half_z();
        const bool through = apron && site.peak < .05f && site.inward.y < -.999f && shore < site.depth + 8;
        const float width = apron ? site.width / 2 + (through ? .51f : .08f) : site.gate.width / 2;
        const float end = through ? shore : Site::strip;
        const auto path = apron ? Quad{site.at(-width, -site.clearance), site.at(width, -site.clearance),
                                       site.at(width, end), site.at(-width, end)}
                                : site.approach();
        const Bounds b(path);
        for (int z = std::max(0, static_cast<int>(b.low.y + grid.half_z()) - 2);
             z < grid.nz && plan.map.center(0, z).y < b.high.y + 2; z++)
            for (int x = std::max(0, static_cast<int>(b.low.x + grid.half_x()) - 2);
                 x < grid.nx && plan.map.center(x, 0).x < b.high.x + 2; x++) {
                const auto p = site.local(plan.map.center(x, z));
                const float along = std::min(p.y + site.clearance - .92f, end + .94f - p.y);
                const float side = width - std::abs(p.x - (apron ? 0 : site.gate.x));
                auto& cell = meshes.mask[static_cast<Id>(z * grid.nx + x)];
                auto coverage =
                    static_cast<unsigned char>(std::clamp(128 + 100 * std::min(side, along), 0.f, 255.f));
                cell.b = std::max(cell.b, coverage);
            }
    }
    return meshes;
}
} // namespace parcels

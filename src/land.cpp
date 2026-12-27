#include "land.hpp"

#include <stdexcept>

namespace parcels {
Bounds::Bounds(const Quad& shape) : low(shape.front()), high(low) {
    for (auto p : shape) {
        low = Vector2Min(low, p);
        high = Vector2Max(high, p);
    }
}

namespace {
float cross(Vector2 a, Vector2 b) {
    return a.x * b.y - a.y * b.x;
}

bool separates(const Quad& a, const Quad& b) {
    for (Id i = 0; i < 4; i++) {
        const auto d = a[(i + 1) % 4] - a[i];
        const float epsilon = 0.0001f * Vector2Length(d);
        if (std::ranges::all_of(b, [&](Vector2 p) { return cross(d, p - a[i]) <= epsilon; })) return true;
    }
    return false;
}
} // namespace

bool overlaps(const Quad& a, const Quad& b) {
    return !separates(a, b) && !separates(b, a);
}

bool valid(const Quad& polygon) {
    for (Id i = 0; i < 4; i++) {
        const auto d = polygon[(i + 1) % 4] - polygon[i];
        if (!(Vector2LengthSqr(d) > 0.0001f && cross(d, polygon[(i + 2) % 4] - polygon[i]) > 0.001f))
            return false;
    }
    return true;
}

void Map::label() {
    regions.clear();
    std::vector<int> queue;
    for (auto& c : cells)
        c.region = 0;
    for (int start = 0; start < grid.nx * grid.nz; ++start) {
        auto& root = cells[static_cast<Id>(start)];
        if (root.kind != Land::free || root.region) continue;
        auto& r = regions.emplace_back();
        root.region = static_cast<int>(regions.size());
        queue.clear();
        queue.push_back(start);
        for (Id i = 0; i < queue.size(); ++i) {
            const int index = queue[i], x = index % grid.nx, z = index / grid.nx;
            ++r.cells;
            r.open |= x <= 2 || z <= 2 || x >= grid.nx - 3 || z >= grid.nz - 3;
            const auto visit = [&](int next) {
                auto& cell = cells[static_cast<Id>(next)];
                if (cell.kind != Land::free || cell.region) return;
                cell.region = root.region;
                queue.push_back(next);
            };
            if (x) visit(index - 1);
            if (x + 1 < grid.nx) visit(index + 1);
            if (z) visit(index - grid.nx);
            if (z + 1 < grid.nz) visit(index + grid.nx);
        }
    }
}

int Map::region(const Quad& shape) const {
    if (!valid(shape)) return 0;
    Bounds b(shape);
    if (!grid.contains(b.low.x, b.low.y) || !grid.contains(b.high.x, b.high.y)) return 0;
    int result = 0;
    for (int z = static_cast<int>(b.low.y + grid.half_z()); z < grid.nz && center(0, z).y < b.high.y + 0.5f;
         ++z)
        for (int x = static_cast<int>(b.low.x + grid.half_x());
             x < grid.nx && center(x, 0).x < b.high.x + 0.5f; ++x) {
            const auto& cell = at(x, z);
            if (result && cell.region == result && cell.kind == Land::free) continue;
            const auto p = center(x, z);
            const Quad square{p - Vector2{.5f, .5f}, p + Vector2{.5f, -.5f}, p + Vector2{.5f, .5f},
                              p + Vector2{-.5f, .5f}};
            if (!overlaps(shape, square)) continue;
            if (!cell.region || result || cell.kind != Land::free) return 0;
            result = cell.region;
        }
    return result;
}

Map extract(const terrain::Field& field, const roads::Graph& graph) {
    const auto grid = field.grid();
    if (grid.spacing != 1) throw std::invalid_argument("Parcel mask requires metre cells");
    Map map{grid, std::vector<Cell>(static_cast<Id>(grid.nx * grid.nz)), {}};
    const auto paint = [&](Vector2 a, Vector2 b, float radius, auto visit) {
        const auto d = b - a;
        const float length2 = Vector2LengthSqr(d);
        int x0 = std::max(0, static_cast<int>(std::min(a.x, b.x) + grid.half_x() - radius));
        int z0 = std::max(0, static_cast<int>(std::min(a.y, b.y) + grid.half_z() - radius));
        for (int z = z0; z < grid.nz && map.center(0, z).y <= std::max(a.y, b.y) + radius; ++z)
            for (int x = x0; x < grid.nx && map.center(x, 0).x <= std::max(a.x, b.x) + radius; ++x) {
                const auto v = map.center(x, z) - a;
                const float t = length2 > 0 ? std::clamp(Vector2DotProduct(d, v) / length2, 0.f, 1.f) : 0.f;
                const auto d2 = Vector2LengthSqr(v - d * t);
                if (d2 <= radius * radius) visit(map.cells[static_cast<Id>(z * grid.nx + x)], d2);
            }
    };
    for (Id i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        const float w = edge.design.width / 2;
        // Include the cell circumradius and the inner shoulder or stair bed.
        const float reach = w + (edge.kind == roads::Class::stair ? 2.16f : 1.10f);
        for (Id k = 1; k < edge.line.size(); ++k)
            paint(edge.line[k - 1].xz, edge.line[k].xz, reach, [&](Cell& c, float d2) {
                if (c.kind != Land::circulation) c = {d2 <= w * w ? Land::circulation : Land::buffer, 0, i};
            });
    }
    for (const auto& n : graph.nodes)
        if (n.incident.size() > 2) {
            float radius = 0;
            for (auto id : n.incident)
                radius = std::max(radius, graph.edges[id].design.width / 2);
            paint(n.site.xz, n.site.xz, radius + 2, [](Cell& c, float) {
                if (c.kind == Land::free) c.kind = Land::buffer;
            });
        }
    for (int z = 0; z < grid.nz; ++z)
        for (int x = 0; x < grid.nx; ++x) {
            auto& cell = map.cells[static_cast<Id>(z * grid.nx + x)];
            if (cell.kind != Land::free) continue;
            auto p = map.center(x, z);
            if (x < 2 || z < 2 || x >= grid.nx - 2 || z >= grid.nz - 2)
                cell.kind = Land::reserve;
            else if (field.sample(p.x, p.y).grade() > 0.68f)
                cell.kind = Land::steep;
        }
    for (auto lookout : terrain::coast.terraces) {
        paint(lookout.center, lookout.center, lookout.radius + 7, [](Cell& c, float) {
            if (c.kind == Land::free) c.kind = Land::reserve;
        });
        // Keep one central clear composition per viewpoint even with tall previews.
        for (auto origin : {lookout.center, lookout.center - Vector2{0, lookout.radius}}) {
            if (!grid.contains(origin.x, origin.y)) continue;
            const float eye = field.ground(origin.x, origin.y) + 1.65f;
            for (int i = 0; i <= 40; i++) {
                const Vector2 target{10.f * static_cast<float>((i % 2 ? 1 : -1) * ((i + 1) / 2)), -165};
                bool clear = true;
                for (int s = 1; s < 500; s++) {
                    float t = static_cast<float>(s) / 500;
                    auto p = Vector2Lerp(origin, target, t);
                    if (field.ground(p.x, p.y) > std::lerp(eye, terrain::coast.plain, t)) {
                        clear = false;
                        break;
                    }
                }
                if (!clear) continue;
                paint(origin, target, 1.3f, [](Cell& c, float) {
                    if (c.kind == Land::free) c.kind = Land::view;
                });
                break;
            }
        }
    }
    map.label();
    // Keep block topology intact across open backland. Two sweeps measure
    // Manhattan distance to the buffered street network in metres.
    std::vector<int> depth(map.cells.size(), 1000);
    for (Id i = 0; i < depth.size(); i++) {
        if (map.cells[i].edge != roads::missing) depth[i] = 0;
        if (i >= static_cast<Id>(grid.nx))
            depth[i] = std::min(depth[i], depth[i - static_cast<Id>(grid.nx)] + 1);
        if (i % static_cast<Id>(grid.nx)) depth[i] = std::min(depth[i], depth[i - 1] + 1);
    }
    for (Id i = depth.size(); i-- > 0;) {
        if (i + static_cast<Id>(grid.nx) < depth.size())
            depth[i] = std::min(depth[i], depth[i + static_cast<Id>(grid.nx)] + 1);
        if ((i + 1) % static_cast<Id>(grid.nx)) depth[i] = std::min(depth[i], depth[i + 1] + 1);
        if (depth[i] > 32 && map.cells[i].kind == Land::free) map.cells[i].kind = Land::remote;
    }
    return map;
}
} // namespace parcels

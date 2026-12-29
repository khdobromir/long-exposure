#include "road_surface.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace roads {
namespace {
struct Projection {
    float distance2{blocked}, height{}, station{}, lateral{}, grade{};
    Id last{};
};

struct Blend {
    float sum{}, weight{}, influence{}, nearest{blocked};
    float receiver{}, distance{blocked}, share{}, approach{1};
};

float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}

// A split through street shares one cross-section across the branch.
const Edge* through(const Graph& graph, Id node) {
    const auto& arms = graph.nodes[node].incident;
    if (arms.size() < 3) return nullptr;
    const auto& main = graph.edges[std::ranges::min(arms, {}, [&](Id id) { return graph.edges[id].kind; })];
    if (main.kind >= Class::passage) return nullptr;
    int peers = 0;
    bool branch = false;
    for (Id id : arms) {
        peers += graph.edges[id].kind == main.kind;
        branch |= graph.edges[id].kind >= Class::local;
    }
    return peers == 2 && branch ? &main : nullptr;
}

// One vote per continuous visit. A hairpin can bring the same street
// back to a sample at a different elevation.
void project(const Edge& edge, terrain::Grid grid, float reach, std::span<Projection> map,
             std::vector<Id>& touched, auto apply) {
    float station = 0;
    for (Id k = 1; k < edge.line.size(); ++k) {
        const auto a = edge.line[k - 1], b = edge.line[k];
        const auto step = b.xz - a.xz;
        const float run = Vector2Length(step);
        const auto unit = step / run;
        const auto bounds = [&](float u, float v, float extent, int cells) {
            const int lo = static_cast<int>(std::ceil((std::min(u, v) + extent - reach) / grid.spacing));
            const int hi = static_cast<int>(std::floor((std::max(u, v) + extent + reach) / grid.spacing));
            return std::pair{std::max(0, lo), std::min(cells, hi)};
        };
        const auto [left, right] = bounds(a.xz.x, b.xz.x, grid.half_x(), grid.nx);
        const auto [top, bottom] = bounds(a.xz.y, b.xz.y, grid.half_z(), grid.nz);
        for (int j = top; j <= bottom; ++j)
            for (int i = left; i <= right; ++i) {
                const Vector2 p{static_cast<float>(i) * grid.spacing - grid.half_x(),
                                static_cast<float>(j) * grid.spacing - grid.half_z()};
                const float along = std::clamp(Vector2DotProduct(p - a.xz, unit), 0.f, run);
                const auto offset = p - (a.xz + unit * along);
                const float dist = Vector2LengthSqr(offset);
                if (dist >= reach * reach) continue;
                const auto index = static_cast<Id>(j * (grid.nx + 1) + i);
                auto& hit = map[index];
                if (!hit.last)
                    touched.push_back(index);
                else if (hit.last + 1 != k)
                    apply(index, std::exchange(hit, Projection{}));
                hit.last = k;
                if (dist >= hit.distance2) continue;
                hit = {dist, std::lerp(a.height, b.height, along / run), station + along,
                       unit.x * offset.y - unit.y * offset.x, std::abs(b.height - a.height) / run, k};
            }
        station += run;
    }
    for (Id index : touched)
        apply(index, std::exchange(map[index], Projection{}));
    touched.clear();
}
// A bend's inner edge climbs faster than its centre. Triangulation
// can transfer that slope onto the centreline. Project each crossed
// triangle's heights onto the permitted directional-grade interval.
int limit_grades(const terrain::Field& original, const Graph& graph, std::span<float> heights, float foot,
                 float max_cut) {
    const auto grid = original.grid();
    struct Constraint {
        Id a, b, c;
        Vector2 direction;
        float rise, limit;
    };
    std::vector<Constraint> constraints;
    // Keep the sub-cell offset when a chord clips a triangle beside a grid vertex.
    struct Position {
        double x, z;
    };
    const auto position = [&](Vector2 p) {
        return Position{(static_cast<double>(p.x) + grid.half_x()) / grid.spacing,
                        (static_cast<double>(p.y) + grid.half_z()) / grid.spacing};
    };
    std::vector<double> cuts;
    for (const auto& edge : graph.edges)
        for (Id i = 1; i < edge.line.size(); ++i) {
            const auto p = position(edge.line[i - 1].xz), q = position(edge.line[i].xz);
            const auto direction = Vector2Normalize(edge.line[i].xz - edge.line[i - 1].xz);
            // Split at grid lines and the NE-SW diagonals, in cell units.
            cuts = {0, 1};
            const auto split = [&](double x, double y) {
                for (double s = std::floor(std::min(x, y)) + 1; s < std::max(x, y); s += 1)
                    cuts.push_back((s - x) / (y - x));
            };
            split(p.x, q.x);
            split(p.z, q.z);
            split(p.x + p.z, q.x + q.z);
            std::ranges::sort(cuts);
            for (Id k = 1; k < cuts.size(); ++k) {
                if (cuts[k] == cuts[k - 1]) continue;
                const double f = (cuts[k - 1] + cuts[k]) / 2;
                const Position t{std::lerp(p.x, q.x, f), std::lerp(p.z, q.z, f)};
                const int x = std::clamp(static_cast<int>(t.x), 0, grid.nx - 1);
                const int z = std::clamp(static_cast<int>(t.z), 0, grid.nz - 1);
                const auto a = static_cast<Id>(z * (grid.nx + 1) + x), c = a + static_cast<Id>(grid.nx + 1);
                const float limit = edge.design.limit * grid.spacing;
                const float rise = limit * (edge.kind >= Class::local ? 0.96f : 0.99f);
                if (t.x - x + t.z - z <= 1)
                    constraints.push_back({a, a + 1, c, direction, rise, limit});
                else
                    constraints.push_back({c + 1, c, a + 1, direction, rise, limit});
            }
        }
    const auto constrain = [&](Id index, float value) {
        const int row = static_cast<int>(index) / (grid.nx + 1);
        const float h = original.vertex(static_cast<int>(index) % (grid.nx + 1), row);
        if (static_cast<float>(row) * grid.spacing - grid.half_z() <= foot) return h;
        return std::clamp(value, h - max_cut, h + max_cut);
    };
    const int passes =
        std::ranges::any_of(graph.edges, [](const Edge& e) { return e.kind >= Class::local; }) ? 320 : 40;
    for (int pass = 0; pass < passes; ++pass) {
        float excess = 0;
        for (auto [i, j, k, d, rise, limit] : constraints) {
            auto& a = heights[i];
            auto& b = heights[j];
            auto& c = heights[k];
            const float actual = (b - a) * d.x + (c - a) * d.y;
            const float error = actual - std::clamp(actual, -rise, rise);
            if (error == 0) continue;
            excess = std::max(excess, std::abs(error));
            const float sum = d.x + d.y;
            const float scale = error / (1 + sum * sum);
            a = constrain(i, a + scale * sum);
            b = constrain(j, b - scale * d.x);
            c = constrain(k, c - scale * d.y);
        }
        if (excess < 0.00005f) break;
    }
    int violations = 0;
    for (auto [i, j, k, d, rise, limit] : constraints) {
        const float actual = (heights[j] - heights[i]) * d.x + (heights[k] - heights[i]) * d.y;
        if (std::abs(actual) > limit) ++violations;
    }
    return violations;
}
} // namespace

Surface integrate(const terrain::Field& original, const Graph& graph, const terrain::Landscape& land,
                  const Settings& settings, std::span<const streets::Stairway> stairs) {
    const auto grid = original.grid();
    const auto size = grid.count();
    std::vector<Projection> samples(size);
    std::vector<Blend> blends(size);
    std::vector<Pavement> pavement(size);
    std::vector<Id> touched;
    struct Approach {
        Id index;
        Vector2 start, end;
        float fraction, weight, verge;
    };
    std::vector<Approach> approaches;
    for (const auto& edge : graph.edges) {
        const float half = edge.design.width / 2;
        const float reach = half + settings.shoulder;
        const Id kind = static_cast<Id>(std::min(edge.kind, Class::passage));
        const Edge* start = through(graph, edge.from);
        const Edge* end = through(graph, edge.to);
        // The first level chord marks the end of each straight stair approach.
        const auto ramp = [&](bool reverse) {
            if (edge.kind != Class::stair) return 0.f;
            const auto& line = edge.line;
            const auto point = [&](Id i) { return line[reverse ? line.size() - i - 1 : i]; };
            for (Id i = 1; i < line.size(); ++i)
                if (point(i).height == point(i - 1).height)
                    return Vector2Distance(point(0).xz, point(i - 1).xz);
            return edge.length;
        };
        const float low = ramp(false), high = ramp(true);
        project(edge, grid, reach, samples, touched, [&](Id index, Projection hit) {
            const float distance = std::sqrt(hit.distance2);
            const float inset = half - distance;
            auto& blend = blends[index];
            auto& finish = pavement[index];
            if (inset > finish.inset[kind]) {
                finish.inset[kind] = inset;
                // Share the longitudinal paint coordinate. Collector paint
                // owns the full road and a triangle beyond its edge.
                if (kind == static_cast<Id>(Class::passage)) {
                    finish.path_offset = hit.lateral / half;
                    if (finish.inset[1] < -1.5f) finish.station = -hit.station;
                }
                if (edge.kind == Class::collector) {
                    finish.lateral = hit.lateral;
                    if (inset >= -1.5f) finish.station = hit.station;
                    finish.marking = std::min(hit.station, edge.length - hit.station);
                }
            }
            if (distance < blend.nearest) {
                blend.nearest = distance;
                finish.grade = hit.grade;
            }
            const float along =
                std::min(start && start->kind == edge.kind ? hit.station : blocked,
                         end && end->kind == edge.kind ? edge.length - hit.station : blocked);
            if (along < reach && distance < blend.distance) {
                blend.distance = distance;
                blend.receiver = hit.height;
                blend.share = smooth((reach - along) / 3) * smooth((inset + 4.5f) / 6.f);
            }
            // The approach has to meet a fixed stair foundation beyond the junction.
            if (edge.kind == Class::stair) {
                const float remaining = std::max(low - hit.station, high - (edge.length - hit.station));
                blend.approach = smooth((remaining + 1) / 6);
                // Keep the blended mouth and the last metre of easing into the level apron.
                // Distribute the intervening climb along each parallel track of the path.
                const bool reverse = hit.station > low;
                const Edge* road = reverse ? end : start;
                const float verge = road ? road->design.width / 2 : 0;
                const float station = reverse ? edge.length - hit.station : hit.station;
                const float a = verge + .5f, b = (reverse ? high : low) - 1;
                if (road && station > a && station < b && inset > -1.5f) {
                    const auto p = edge.line.front().xz, q = edge.line.back().xz;
                    const auto axis = Vector2Normalize(q - p);
                    const auto origin = (reverse ? q : p) + Vector2{-axis.y, axis.x} * hit.lateral;
                    const auto dir = reverse ? Vector2Negate(axis) : axis;
                    approaches.push_back({index, origin + dir * a, origin + dir * b,
                                          (station - a) / (b - a), smooth(1 + inset / 1.5f), verge});
                }
            }
            const float influence = smooth((reach - distance) / settings.shoulder);
            const float scale = 1 + hit.distance2;
            const float weight = influence / (scale * scale);
            blend.sum += weight * hit.height;
            blend.weight += weight;
            blend.influence = std::max(blend.influence, influence);
        });
    }
    std::vector<float> heights(size);
    for (int j = 0; j <= grid.nz; ++j) {
        const float z = static_cast<float>(j) * grid.spacing - grid.half_z();
        for (int i = 0; i <= grid.nx; ++i) {
            const auto index = static_cast<Id>(j * (grid.nx + 1) + i);
            const float h = original.vertex(i, j);
            heights[index] = h;
            const auto blend = blends[index];
            if (blend.weight == 0 || z <= land.foot) continue;
            const float target =
                std::lerp(blend.sum / blend.weight, blend.receiver, blend.share * blend.approach);
            const float limit = settings.routing.max_cut;
            const float change = std::clamp((target - h) * blend.influence, -limit, limit);
            heights[index] = h + change;
        }
    }
    if (!approaches.empty()) {
        const terrain::Field blended(grid, heights);
        for (auto [index, a, b, t, weight, verge] : approaches) {
            const int row = static_cast<int>(index) / (grid.nx + 1);
            if (static_cast<float>(row) * grid.spacing - grid.half_z() <= land.foot) continue;
            const float h = original.vertex(static_cast<int>(index) % (grid.nx + 1), row);
            const float target =
                std::lerp(blended.sample(a.x, a.y).height, blended.sample(b.x, b.y).height, t);
            weight *= smooth(blends[index].distance - verge + .6f);
            const float limit = settings.routing.max_cut;
            heights[index] = std::clamp(std::lerp(heights[index], target, weight), h - limit, h + limit);
        }
    }
    const int violations = limit_grades(original, graph, heights, land.foot, settings.routing.max_cut);
    terrain::Field field(grid, std::move(heights), stairs);
    for (int j = 0; j <= grid.nz; ++j)
        for (int i = 0; i <= grid.nx; ++i) {
            const auto index = static_cast<Id>(j * (grid.nx + 1) + i);
            pavement[index].change = field.vertex(i, j) - original.vertex(i, j);
        }
    return {std::move(field), std::move(pavement), violations};
}

std::vector<RoadMesh> extract_roads(const Surface& surface, std::span<terrain::Section> sections) {
    const auto grid = surface.field.grid();
    std::vector<RoadMesh> meshes;
    for (auto& section : sections) {
        const Id count = section.positions.size() / 3;
        std::vector<Id> samples(count), remap(count, missing);
        std::vector<bool> touched(count);
        for (Id i = 0; i < count; ++i) {
            const auto x = std::lround((section.positions[i * 3] + grid.half_x()) / grid.spacing);
            const auto z = std::lround((section.positions[i * 3 + 2] + grid.half_z()) / grid.spacing);
            samples[i] = static_cast<Id>(z * (grid.nx + 1) + x);
            const auto& finish = surface.pavement[samples[i]];
            touched[i] = finish.change != 0 || std::ranges::max(finish.inset) >= -grid.spacing;
        }
        RoadMesh mesh;
        auto& road = mesh.surface;
        auto& indices = section.indices;
        Id kept = 0;
        for (Id i = 0; i < indices.size(); i += 3) {
            if (!touched[indices[i]] && !touched[indices[i + 1]] && !touched[indices[i + 2]]) {
                for (Id j = 0; j < 3; ++j)
                    indices[kept++] = indices[i + j];
                continue;
            }
            for (Id j = 0; j < 3; ++j) {
                const Id vertex = indices[i + j];
                if (remap[vertex] == missing) {
                    remap[vertex] = road.positions.size() / 3;
                    for (Id k = 0; k < 3; ++k) {
                        road.positions.push_back(section.positions[3 * vertex + k]);
                        road.normals.push_back(section.normals[3 * vertex + k]);
                    }
                    const auto& p = surface.pavement[samples[vertex]];
                    mesh.bands.insert(mesh.bands.end(), p.inset.begin(), p.inset.begin() + 3);
                    for (Id n = 3; n < 6; ++n)
                        mesh.minor.push_back(
                            static_cast<unsigned char>(std::clamp(p.inset[n] * 63 + 128, 0.f, 255.f)));
                    mesh.minor.push_back(static_cast<unsigned char>(
                        std::clamp(std::round(p.path_offset * 40) + 128, 0.f, 255.f)));
                    mesh.bands.push_back(p.grade);
                    mesh.paint.insert(mesh.paint.end(), {p.lateral, p.station});
                    mesh.grading.insert(mesh.grading.end(), {p.change, p.marking});
                }
                road.indices.push_back(static_cast<unsigned short>(remap[vertex]));
            }
        }
        indices.resize(kept);
        if (!road.indices.empty()) meshes.push_back(std::move(mesh));
    }
    return meshes;
}
} // namespace roads

#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace roads {
float radius(Vector2 a, Vector2 b, Vector2 c) {
    const auto u = b - a, v = c - b;
    const float twice_area = std::abs(u.x * v.y - u.y * v.x);
    return twice_area > 0 ? Vector2Length(u) * Vector2Length(v) * Vector2Distance(a, c) / (2 * twice_area)
                          : blocked;
}

namespace {
std::vector<Vector2> resample(std::span<const Vector2> path, float spacing) {
    float length = 0;
    for (Id i = 1; i < path.size(); ++i)
        length += Vector2Distance(path[i - 1], path[i]);
    const int count = std::max(1, static_cast<int>(std::ceil(length / spacing)));
    std::vector<Vector2> points{path.front()};
    points.reserve(static_cast<Id>(count) + 1);
    float base = 0;
    int index = 1;
    for (Id i = 1; i < path.size(); ++i) {
        const float run = Vector2Distance(path[i - 1], path[i]);
        if (run == 0) continue;
        while (index < count) {
            const float s = length * static_cast<float>(index) / static_cast<float>(count);
            if (s > base + run) break;
            points.push_back(Vector2Lerp(path[i - 1], path[i], (s - base) / run));
            ++index;
        }
        base += run;
    }
    points.push_back(path.back());
    return points;
}

// Symmetric triangular filter. Shrink at the ends to retain the exact junctions.
template <typename T> void smooth(std::vector<T>& values, Id window) {
    const auto input = values;
    for (Id i = 1; i + 1 < values.size(); ++i) {
        const Id n = std::min({i, values.size() - i - 1, window});
        T sum{};
        for (Id j = 0; j < n; ++j)
            sum += (input[i - n + j] + input[i + n - j]) * static_cast<float>(j + 1);
        const float w = static_cast<float>(n + 1);
        values[i] = (sum + input[i] * w) / (w * w);
    }
}
} // namespace

std::vector<Point> round_corners(std::span<const Vector2> raw, Design design, float spacing,
                                 float smoothing) {
    std::vector<Vector2> corners{raw.front()};
    for (Id i = 1; i + 1 < raw.size(); ++i)
        if (std::abs(Vector2Angle(raw[i] - raw[i - 1], raw[i + 1] - raw[i])) > 0.001f)
            corners.push_back(raw[i]);
    corners.push_back(raw.back());

    // Keep chord error small relative to the three-point curvature measurement
    // when the final fallback must preserve a near-limit fillet.
    const float chord = smoothing > 0 ? 0.25f : spacing / 8;
    std::vector<Vector2> arcs{corners.front()};
    for (Id i = 1; i + 1 < corners.size(); ++i) {
        const auto p = corners[i], in = p - corners[i - 1], out = corners[i + 1] - p;
        const float angle = Vector2Angle(in, out);
        const float tangent = std::tan(std::abs(angle) / 2);
        // Share every straight equally with the adjoining corner.
        const float r =
            std::min(4 * design.radius, 0.5f * std::min(Vector2Length(in), Vector2Length(out)) / tangent);
        const auto direction = Vector2Normalize(in);
        const auto normal = Vector2{-direction.y, direction.x} * std::copysign(r, angle);
        const auto center = p - direction * (r * tangent) + normal;
        const int steps = static_cast<int>(std::ceil(std::abs(angle) * r / chord));
        for (int j = 0; j <= steps; ++j)
            arcs.push_back(center -
                           Vector2Rotate(normal, angle * static_cast<float>(j) / static_cast<float>(steps)));
    }
    arcs.push_back(corners.back());
    if (smoothing > 0) {
        arcs = resample(arcs, spacing / 2);
        smooth(arcs, static_cast<Id>(smoothing * 2 / spacing));
    }
    std::vector<Point> result;
    for (auto p : resample(arcs, spacing))
        result.push_back({p, 0});
    return result;
}

bool build_profile(std::span<Point> line, float start, float end, const terrain::Field& field,
                   const Request& request, const Settings& settings) {
    std::vector<float> heights, distance(line.size());
    heights.reserve(line.size());
    for (Id i = 0; i < line.size(); ++i) {
        const auto p = line[i].xz;
        heights.push_back(field.sample(p.x, p.y).height);
        if (i) distance[i] = distance[i - 1] + Vector2Distance(p, line[i - 1].xz);
    }
    heights.front() = start;
    heights.back() = end;
    const auto window = static_cast<Id>(settings.profile_window / settings.sample_spacing);
    smooth(heights, window);
    // Keep every sample reachable from both fixed endpoints. Two passes
    // prevent an isolated high sample from forcing a long one-sided ramp.
    const float limit = request.design.limit * 0.98f;
    if (std::abs(start - end) > limit * distance.back()) return false;
    for (Id i = 1; i < heights.size(); ++i) {
        const float range = limit * distance[i];
        heights[i] = std::clamp(heights[i], start - range, start + range);
    }
    for (Id i = heights.size() - 1; i > 0; --i) {
        const float range = limit * (distance[i] - distance[i - 1]);
        heights[i - 1] = std::clamp(heights[i - 1], heights[i] - range, heights[i] + range);
    }
    smooth(heights, window / 2);
    // Final projection after smoothing, including the endpoint constraint.
    line.front().height = start;
    for (Id i = 1; i < line.size(); ++i) {
        const float range = limit * (distance[i] - distance[i - 1]);
        const float remaining = limit * (distance.back() - distance[i]);
        const float h = std::clamp(heights[i], end - remaining, end + remaining);
        line[i].height = std::clamp(h, line[i - 1].height - range, line[i - 1].height + range);
    }
    line.back().height = end;
    return true;
}

bool valid_path(std::span<const Point> line, const terrain::Field& field, const Request& request,
                const Settings& settings, float center_cut) {
    const auto d = request.design;
    const auto grid = field.grid();
    const float half = d.width / 2;
    float distance = 0;
    for (Id i = 0; i < line.size(); ++i) {
        const auto [p, y] = line[i];
        if (!std::isfinite(y) || !grid.contains(p.x, p.y) || std::abs(p.y) > grid.half_z() - half ||
            (!request.entrances && std::abs(p.x) > grid.half_x() - half))
            return false;
        if (i) {
            const float run = Vector2Distance(p, line[i - 1].xz);
            if (run < 0.01f || std::abs(y - line[i - 1].height) > d.limit * run) return false;
            distance += run;
        }
        if (i && i + 1 < line.size() && radius(line[i - 1].xz, p, line[i + 1].xz) < d.radius) return false;
        const auto unit =
            Vector2Normalize(line[std::min(i + 1, line.size() - 1)].xz - line[i ? i - 1 : 0].xz);
        const float base = field.sample(p.x, p.y).height;
        if (std::abs(y - base) > center_cut) return false;
        for (float offset : {half, -half}) {
            const auto q = p + Vector2{-unit.y, unit.x} * offset;
            if (!grid.contains(q.x, q.y)) return false;
            const float h = field.sample(q.x, q.y).height;
            if (std::abs(h - y) > settings.routing.max_cut ||
                std::abs(h - base) > settings.routing.max_cross * half)
                return false;
        }
        for (auto area : request.protected_areas)
            if (Vector2Distance(p, area.center) < area.radius + half) return false;
        if (Vector2Distance(p, request.from.point) > request.from.apron &&
            Vector2Distance(p, request.to.point) > request.to.apron)
            for (auto area : request.occupied) {
                const float clearance = area.radius + half + 1;
                if (Vector2DistanceSqr(p, area.center) < clearance * clearance) return false;
            }
        // Exclude the continuous local strip when checking returning bends.
        float along = distance;
        for (Id j = 0; j < i && along > 2 * d.width; ++j) {
            if (Vector2DistanceSqr(p, line[j].xz) < (d.width + 1) * (d.width + 1)) return false;
            along -= Vector2Distance(line[j + 1].xz, line[j].xz);
        }
    }
    return true;
}
} // namespace roads

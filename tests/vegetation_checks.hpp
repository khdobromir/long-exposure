#pragma once
#include "vegetation.hpp"

namespace survey {
// All survey rays run towards decreasing Z. Cull by the two ray slopes
// before constructing the same mesh as the renderer for a possible hit.
inline bool planting_hit(const terrain::Field& field, Ray ray, float& distance) {
    constexpr int size = vegetation::resolution;
    static const auto mask = vegetation::leaves();
    const float dx = -ray.direction.x / ray.direction.z;
    const float dy = -ray.direction.y / ray.direction.z;
    bool hit = false;
    for (const auto& p : field.plants()->plants) {
        const float dz = ray.position.z - p.base.y;
        const float r = p.spread;
        if (dz < -r || dz - r > -distance * ray.direction.z ||
            std::abs(ray.position.x + dx * dz - p.base.x) > r * (1 + std::abs(dx)))
            continue;
        const float y = ray.position.y + dy * dz - p.ground;
        // Folded low sprays extend below their anchor on sloping ground.
        if (y > 1.08f * p.height + r * std::abs(dy) || y < -p.height * .27f - .05f - r * std::abs(dy))
            continue;
        const auto parts = vegetation::mesh({&p, 1});
        const auto& batch = parts.front();
        const auto& m = batch.surface;
        const auto vertex = [&](std::size_t i) {
            return Vector3{m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]};
        };
        for (std::size_t i = 0; i < m.indices.size(); i += 3) {
            const auto a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
            const auto u = vertex(a), v = vertex(b), w = vertex(c);
            const auto h = GetRayCollisionTriangle(ray, u, v, w);
            if (!h.hit || h.distance >= distance) continue;
            const auto kind = batch.colors[a].a;
            if (vegetation::cutout(kind)) {
                const auto f = Vector3Barycenter(h.point, u, v, w);
                const auto texel = [&](std::size_t axis) {
                    const float t = batch.uv[a * 2u + axis] * f.x + batch.uv[b * 2u + axis] * f.y +
                                    batch.uv[c * 2u + axis] * f.z;
                    return static_cast<std::size_t>(std::clamp(t * size, 0.f, float(size - 1)));
                };
                if (mask[texel(1) * size + texel(0)].r < 102) continue;
            }
            hit = true;
            distance = h.distance;
        }
    }
    return hit;
}
} // namespace survey

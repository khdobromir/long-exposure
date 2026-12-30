#pragma once
#include "buildings.hpp"
#include "exploration.hpp"
#include "parcel_checks.hpp"

namespace survey {
using buildings::Building;
using buildings::Rect;
using roads::Id;

inline Rect extent(const Building& b) {
    auto q = b.cover();
    const float front = b.canopy.width() > 0 ? b.canopy.front : b.base.front;
    if (b.balcony.width() > 0) q.front = std::min(q.front, b.balcony.front);
    q.left = std::min(q.left, b.upper.left - .11f);
    q.right = std::max(q.right, b.upper.right + .11f);
    q.back = std::max(q.back, b.upper.back + .11f);
    q.front = std::min(q.front, b.upper.front - .11f);
    return {std::min(q.left, b.base.left - .11f), std::min({q.front, front, b.base.front - .11f}),
            std::max(q.right, b.base.right + .11f), std::max(q.back, b.base.back)};
}

inline bool accessible(const terrain::Field& field, const parcels::Site& s, const Building& b) {
    const auto start = s.at(s.gate.x, -s.clearance);
    Observer walker(field, {{start.x, 0, start.y}, std::atan2(s.inward.x, -s.inward.y) * RAD2DEG});
    const auto local = [&]() {
        const auto p = walker.view().position;
        return s.local({p.x, p.z});
    };
    for (bool entering : {true, false}) {
        const float stop = entering ? b.base.front - tuning::radius : -s.clearance;
        for (int i = 0; i < 130; i++) {
            const float last = walker.view().position.y;
            walker.update({.forward = entering, .back = !entering}, .05f, true, {}, &field);
            if (std::abs(walker.view().position.y - last) > .09f || std::abs(local().x - s.gate.x) > .04f)
                return false;
            if (!entering && local().y <= stop) break;
        }
        if (entering && (std::abs(local().y - stop) > .001f ||
                         std::abs(walker.view().position.y - s.level - tuning::eye) > .001f))
            return false;
        if (!entering && local().y > stop + .01f) return false;
    }
    return true;
}

struct Triangle {
    Vector3 a, b, c;
    bool roof;
};

struct Shell {
    BoundingBox bounds;
    std::vector<Triangle> triangles;
};

// Keep the openings between rails. Only the indexed faces occlude a photograph.
inline void append_boundaries(std::vector<Shell>& shells, const std::vector<buildings::Batch>& boundaries,
                              const parcels::Meshes& meshes, const buildings::StreetMeshes& utilities,
                              const infrastructure::Network& network) {
    auto add = [&](const terrain::Section& mesh, std::span<const float> material) {
        const auto vertex = [&](Id i) {
            const Id k = mesh.indices[i] * 3;
            return Vector3{mesh.positions[k], mesh.positions[k + 1], mesh.positions[k + 2]};
        };
        Shell* group = nullptr;
        for (Id i = 0; i < mesh.indices.size(); i += 3) {
            if (!material.empty() && material[mesh.indices[i] * 4] != 4) continue;
            const auto a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
            if (!group || group->triangles.size() >= 64) {
                group = &shells.emplace_back();
                group->bounds = {a, a};
            }
            group->triangles.push_back({a, b, c, false});
            for (auto v : {a, b, c}) {
                group->bounds.min = Vector3Min(group->bounds.min, v);
                group->bounds.max = Vector3Max(group->bounds.max, v);
            }
        }
    };
    for (const auto& batch : boundaries) add(batch.surface, {});
    for (const auto& batch : meshes.terraces) add(batch.surface, batch.material);
    for (const auto& batch : utilities.hardware) add(batch.surface, {});
    // Measure physical diameter, independent of pixel coverage and the observer's FOV.
    for (const auto& wire : network.spans) {
        const Vector3 r{wire.radius, wire.radius, wire.radius};
        auto& shell = shells.emplace_back();
        shell.bounds = {wire.a - r, wire.a + r};
        shell.triangles.reserve(static_cast<Id>(wire.segments) * 16);
        const auto side = Vector3Normalize(Vector3CrossProduct(wire.b - wire.a, {0, 1, 0}));
        std::array<Vector3, 8> last{};
        for (int i = 0; i <= wire.segments; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(wire.segments);
            const auto v = wire.point(t);
            shell.bounds.min = Vector3Min(shell.bounds.min, v - r);
            shell.bounds.max = Vector3Max(shell.bounds.max, v + r);
            auto tangent = wire.b - wire.a;
            tangent.y -= 4 * wire.sag * (1 - 2 * t);
            const auto up = Vector3Normalize(Vector3CrossProduct(side, tangent));
            std::array<Vector3, 8> ring{};
            for (Id j = 0; j < ring.size(); ++j) {
                const float a = static_cast<float>(j) * PI / 4;
                ring[j] = v + (side * std::cos(a) + up * std::sin(a)) * wire.radius;
            }
            if (i > 0) {
                for (Id j = 0; j < ring.size(); ++j) {
                    const auto k = (j + 1) % ring.size();
                    shell.triangles.push_back({last[j], ring[j], ring[k], false});
                    shell.triangles.push_back({last[j], ring[k], last[k], false});
                }
            }
            last = ring;
        }
    }
}

struct BuildingAudit {
    int invalid{}, unsupported{}, overlaps{}, circulation{}, inaccessible{};
    bool good() const { return !(invalid || unsupported || overlaps || circulation || inaccessible); }

    void site(const terrain::Field& field, Id i) {
        const auto& plan = *field.development();
        const auto& lots = field.architecture()->lots;
        const auto& s = plan.sites[i];
        const auto& b = lots[i];
        if (s.id != b.site) ++invalid;
        if (b.view_gap) return;
        const auto front = s.local(s.footprint[0]), back = s.local(s.footprint[2]);
        for (auto q : {b.base, b.upper}) {
            if (q.width() < 2.5f || q.depth() < 2.5f || q.left < front.x - .0001f ||
                q.front < front.y - .0001f || q.right > back.x + .0001f || q.back > back.y + .0001f)
                ++invalid;
        }
        for (auto p : b.base.corners(s))
            if (plan.platform(p) != &s || std::abs(field.ground(p.x, p.y) - s.level) > .0001f) ++unsupported;
        if (b.access.width() > 0) {
            const auto inner = b.upper.expand(-.16f);
            if (b.access.left <= inner.left || b.access.right >= inner.right ||
                b.access.front <= inner.front || b.access.back >= inner.back)
                ++invalid;
        }
        if (b.floors < 1 || b.floors > 6 || (b.family == buildings::Family::apartment && b.floors < 3))
            ++invalid;
        if (b.balcony.width() > 0) {
            const auto q = b.balcony;
            if (b.floors < 2 || b.business() || b.skirt() || q.width() < 2 || q.front < s.gate.run + .37f ||
                q.left < b.upper.left || q.right > b.upper.right || q.back != b.upper.front ||
                q.depth() < .67f || q.depth() > 1.14f ||
                (b.canopy.width() > 0 && b.first - .14f < b.lintel() + .30f))
                ++invalid;
        }
        const auto bound = extent(b).corners(s);
        if (!parcels::valid(bound) || plan.map.region(bound) != s.region) ++circulation;
        for (auto p : bound)
            if (plan.platform(p) != &s) ++circulation;
        for (Id j = 0; j < i; j++) {
            if (lots[j].view_gap) continue;
            const auto& other = plan.sites[j];
            const auto rect = extent(lots[j]).corners(other);
            overlaps += parcels::overlaps(bound, rect);
            circulation +=
                parcels::overlaps(bound, other.approach()) || parcels::overlaps(s.approach(), rect);
        }
        inaccessible += !accessible(field, s, b);
    }

    // Inspect the actual triangles, including end walls, reverse soffits and the parapet well.
    std::vector<Triangle> triangles(const parcels::Site& s, const Building& b) {
        std::vector<buildings::Batch> batches;
        buildings::append(batches, s, b);
        std::vector<Triangle> result;
        if (b.view_gap) {
            invalid += !batches.empty();
            return result;
        }
        const auto bound = extent(b);
        int entrances = 0, balcony_doors = 0;
        float bottom = 1e6f, top = -1e6f;
        double projected = 0;
        for (auto& batch : batches) {
            const auto& m = batch.surface;
            const auto read = [](const auto& data, Id i) {
                return Vector3{data.at(i * 3), data.at(i * 3 + 1), data.at(i * 3 + 2)};
            };
            for (Id i = 0; i < m.indices.size(); i += 3) {
                const auto n = m.indices[i];
                auto a = read(m.positions, n), c = read(m.positions, m.indices.at(i + 1)),
                     d = read(m.positions, m.indices.at(i + 2));
                const auto cross = Vector3CrossProduct(c - a, d - a);
                const auto normal = read(m.normals, n);
                using buildings::Finish;
                const auto kind = static_cast<Finish>(batch.colors.at(n).a);
                const bool roof = kind == Finish::roof || kind == Finish::tile || kind == Finish::seam;
                if (kind == Finish::entrance) {
                    const auto p = s.local({a.x, a.z});
                    const auto t = s.local({d.x, d.z});
                    if (!(std::min(p.x, t.x) < s.gate.x && std::max(p.x, t.x) > s.gate.x &&
                          std::abs(p.y - b.base.front + .108f) < .0001f && std::abs(a.y - s.level) < .0001f))
                        ++invalid;
                    ++entrances;
                }
                if ((kind >= Finish::glass && kind <= Finish::lattice) || kind == Finish::display ||
                    kind == Finish::shop_glass ||
                    kind == Finish::blinds || kind == Finish::privacy || kind == Finish::balcony_door) {
                    const float sill = std::min({a.y, c.y, d.y}) - s.level;
                    const float head = std::max({a.y, c.y, d.y}) - s.level;
                    const float ceiling =
                        sill < b.first ? b.first
                                       : b.first + b.floor * (1 + std::floor((sill - b.first) / b.floor));
                    if (!(sill > 0 && head > sill && head < ceiling && head < b.deck())) ++invalid;
                    if (kind == Finish::balcony_door) {
                        ++balcony_doors;
                        if (sill < b.first) ++invalid;
                        if (b.balcony.width() > 0) {
                            for (auto v : {a, c, d}) {
                                const auto x = s.local({v.x, v.z}).x;
                                if (x <= b.balcony.left || x >= b.balcony.right) ++invalid;
                            }
                        }
                    }
                }
                // Measure tilt independently of triangle area, especially at broad gables.
                if (!(Vector3DotProduct(Vector3Normalize(cross), normal) > .999f) || (roof && cross.y <= 0) ||
                    (kind == Finish::wall && std::abs(normal.y) > .0001f))
                    ++invalid;
                if (roof) projected += cross.y * .5;
                for (auto p : {a, c, d}) {
                    const auto v = s.local({p.x, p.z});
                    if (!(v.x >= bound.left - .0001f && v.x <= bound.right + .0001f &&
                          v.y >= bound.front - .0001f && v.y <= bound.back + .0001f && std::isfinite(p.y)))
                        ++invalid;
                    bottom = std::min(bottom, p.y);
                    top = std::max(top, p.y);
                }
                result.push_back({a, c, d, roof});
            }
        }
        if (entrances != 2) ++invalid;
        if (b.family == buildings::Family::apartment ? balcony_doors < 4 * (b.floors - 1)
                                                     : balcony_doors != (b.balcony.width() > 0 ? 2 : 0))
            ++invalid;
        const auto area = [](Rect r) { return r.width() * r.depth(); };
        double expected = area(b.cover()) + area(b.canopy) + std::max(0.f, area(b.base) - area(b.upper));
        if (b.skirt()) expected += area(b.cover()) - area(b.base);
        if (b.family == buildings::Family::commercial || b.family == buildings::Family::apartment)
            expected +=
                b.upper.width() * (b.family == buildings::Family::apartment ? .86 : .28) * (b.floors - 1);
        if (std::abs(projected - expected) > .003 || std::abs(top - s.level - b.height()) > .0001f) ++invalid;
        if (std::abs(bottom - s.level) > .0001f) ++unsupported;
        return result;
    }
};
} // namespace survey

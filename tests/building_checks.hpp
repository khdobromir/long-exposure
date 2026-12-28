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
    return {std::min(q.left, b.base.left), std::min(q.front, front), std::max(q.right, b.base.right),
            std::max(q.back, b.base.back)};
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
        std::vector<parcels::Batch> batches;
        buildings::append(batches, s, b);
        std::vector<Triangle> result;
        if (b.view_gap) {
            invalid += !batches.empty();
            return result;
        }
        const auto bound = extent(b);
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
                const bool roof = batch.material.at(n * 4 + 3) == -2;
                // Measure tilt independently of triangle area, especially at broad gables.
                if (!(Vector3DotProduct(Vector3Normalize(cross), normal) > .999f) || (roof && cross.y <= 0) ||
                    (!roof && Vector3Normalize(cross).y > .0001f))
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

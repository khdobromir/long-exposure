#pragma once
#include "land.hpp"

namespace parcels {
enum class Use { shop, mixed, house, hillside };
enum class Reason { space, occupied, access, relief, gap, bend };
struct Rejection {
    Vector2 position;
    Reason reason;
};

struct Entrance {
    float x{}, height{}, run{}, width{};
    int steps{};
};

struct Site {
    std::uint64_t id{};
    int region{};
    Id edge{}, secondary{roads::missing};
    int side{};
    float station{}, clearance{}; // distance along edge and from pavement to frontage
    Vector2 origin{}, tangent{}, inward{};
    float width{}, depth{}, skew{}; // rear depths are depth +/- skew
    Use use{};
    Entrance gate;
    float level{}, cut{}, fill{}, peak{};
    bool vehicle{}, landing{};
    Quad footprint{}, envelope{};
    std::optional<Quad> garden; // An ungraded rear extension sharing part of the back edge.
    Id first_wall{}, wall_count{};

    Vector2 at(float x, float z) const { return origin + tangent * x + inward * z; }
    Vector2 local(Vector2 p) const {
        return {Vector2DotProduct(p - origin, tangent), Vector2DotProduct(p - origin, inward)};
    }
    Quad shape(float margin = 0) const;
    Quad approach() const;
    float rear(float x) const { return depth + 2 * x * skew / width; }
    struct Tread {
        float begin, end, y, z;
    };
    Tread tread(int index) const;
    float contact(float x, float z) const;
    static constexpr float strip = 0.36f;
};

struct Wall {
    Vector2 a, b;
    float outside_a, outside_b, inside_a, inside_b;
    float exposure() const {
        return std::max(std::abs(outside_a - inside_a), std::abs(outside_b - inside_b));
    }
};

struct Plan {
    Map map;
    std::vector<Site> sites;
    std::vector<Wall> walls;
    std::vector<Rejection> rejected;
    std::vector<std::vector<Id>> bins;
    double land_ms{}, subdivision_ms{}, eligibility_ms{}, terrace_ms{}, access_ms{}, surface_ms{};
    static constexpr int pitch = 8;
    int columns() const { return (map.grid.nx + pitch - 1) / pitch; }
    int bin(Vector2 p) const;
    void visit(const Quad& shape, auto apply) const {
        const Bounds b(shape);
        const int stride = columns();
        const auto lo = bin(b.low), hi = bin(b.high);
        for (int z = lo / stride; z <= hi / stride; ++z)
            for (int x = lo % stride; x <= hi % stride; ++x)
                apply(static_cast<Id>(z * stride + x));
    }
    std::span<const Id> near(Vector2 p) const {
        if (!map.grid.contains(p.x, p.y)) return {};
        return bins[static_cast<Id>(bin(p))];
    }
    const Site* platform(Vector2 p) const;
};

Plan develop(const terrain::Field& field, const streets::District& district, terrain::Seed seed);
std::optional<Reason> fit(Site& site, const terrain::Field& field, Plan& plan, terrain::Seed seed);
void build_walls(Plan& plan, const terrain::Field& field);
} // namespace parcels

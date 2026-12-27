#pragma once

#include "terrain.hpp"

#include <limits>

namespace roads {
enum class Class { tram, collector, residential, local, lane, passage, stair };

struct Design {
    float width, preferred, limit, radius; // metres, rise/run, rise/run, metres
    float bend;                            // cost coefficient in square metres
};

constexpr std::array designs{
    Design{16, 0.03f, 0.055f, 30, 240},
    Design{7, 0.08f, 0.14f, 10, 90},
    Design{4.5f, 0.12f, 0.19f, 5, 38},
};

struct Parameters {
    float spacing{4};
    float grade{0.42f}, excess{5}, cross{2};
    float max_cross{0.65f}, max_cut{2.1f};
    float setback{2}, boundary{0.5f};
    int budget{76000};
};

struct Disc {
    Vector2 center; // X,Z
    float radius;
};

struct Terminal {
    Vector2 point;
    // Outgoing arms already present at an intended connection, unit directions.
    std::array<Vector2, 2> arms{};
    float apron{};
};

struct Request {
    Terminal from, to;
    Design design;
    std::span<const Disc> protected_areas{};
    std::span<const Disc> occupied{}; // union of existing road footprints
    bool entrances{};                 // allow east/west tram portals
};

enum class Failure { none, invalid, departure, arrival, exhausted, budget, geometry };
const char* describe(Failure failure);

struct Route {
    std::vector<Vector2> points;
    Failure failure{};
    float cost{};
    int expanded{};
    std::size_t frontier{}, bytes{};
};

constexpr float blocked = std::numeric_limits<float>::infinity();

// Cost through a bend between two directed steps (vectors include the lengths).
float turn_cost(Vector2 before, Vector2 after, Design design);
float segment_cost(const terrain::Field& field, const Request& request, Vector2 a, Vector2 b,
                   const Parameters& params = {});

Route route(const terrain::Field& field, const Request& request, const Parameters& params = {},
            bool dijkstra = false);
} // namespace roads

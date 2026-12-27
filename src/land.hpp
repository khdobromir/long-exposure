#pragma once

#include "streets.hpp"

#include <raymath.h>

namespace parcels {
using roads::Id;
using Quad = std::array<Vector2, 4>;

struct Bounds {
    Vector2 low, high;
    explicit Bounds(const Quad& shape);
};

bool overlaps(const Quad& a, const Quad& b);
bool valid(const Quad& polygon);

enum class Land : unsigned char { free, circulation, buffer, reserve, view, steep, remote };
struct Cell {
    Land kind{};
    int region{};
    roads::Id edge{roads::missing};
};
struct Region {
    int cells{}, sites{};
    bool open{};
};

// One cell per square metre. Region zero is outside the available land.
struct Map {
    terrain::Grid grid;
    std::vector<Cell> cells;
    std::vector<Region> regions;
    const Cell& at(int x, int z) const { return cells[static_cast<Id>(z * grid.nx + x)]; }
    Vector2 center(int x, int z) const {
        return {static_cast<float>(x) + 0.5f - grid.half_x(), static_cast<float>(z) + 0.5f - grid.half_z()};
    }
    void label();
    int region(const Quad& shape) const;
};
Map extract(const terrain::Field& field, const roads::Graph& graph);
} // namespace parcels

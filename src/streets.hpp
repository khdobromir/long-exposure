#pragma once

#include "roads.hpp"

#include <optional>

namespace streets {
using roads::Class;
using roads::Graph;
using roads::Id;
using roads::Point;

constexpr roads::Design local{3.8f, 0.10f, 0.18f, 6, 0};
constexpr roads::Design lane{2.7f, 0.13f, 0.21f, 3, 0};
constexpr roads::Design passage{1.9f, 0.15f, 0.25f, 0, 0};
constexpr roads::Design stair{2.1f, 0.4f, 0.76f, 0, 0};

constexpr bool pedestrian(Class kind) {
    return kind == Class::passage || kind == Class::stair;
}

std::optional<Stairway> fit_stairs(Point bottom, Point top, float width);
terrain::Section build_stairs(std::span<const Stairway> stairs);

float variation(terrain::Seed seed, Vector2 p);

struct Guidance {
    Vector2 axis;
    float suitability, hillside;
};
Guidance guidance(const terrain::Field& field, Vector2 p, Vector2 corridor, float distance);

std::vector<float> distances(const Graph& graph, Id start, bool walking);

struct Shortcut {
    Id edge;
    float before, saved;
};

struct Cell {
    Vector2 center;
    Guidance guide;
    float depth;
};

struct District {
    std::vector<Cell> field;
    Graph graph;
    std::vector<Shortcut> shortcuts;
    std::vector<Stairway> stairs;
    int streets{}, loops{}, rejected{}, rejected_paths{};
    double field_ms{}, growth_ms{}, analysis_ms{}, path_ms{}, stair_ms{};
    std::size_t index_bytes{};
};

District grow(const terrain::Field& field, const Graph& primary, terrain::Seed seed);
} // namespace streets

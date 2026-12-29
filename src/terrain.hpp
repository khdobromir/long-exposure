#pragma once

#include "stairs.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <memory>
#include <vector>

namespace vegetation { struct Planting; }
namespace parcels {
struct Plan;
}

namespace buildings {
struct Layout;
}
namespace streets {
struct District;
}

namespace terrain {
using Seed = std::uint32_t;
constexpr Seed default_seed = 42;

struct Grid {
    int nx{400}, nz{400}; // cells, not samples
    float spacing{1};

    float half_x() const { return static_cast<float>(nx) * spacing / 2; }
    float half_z() const { return static_cast<float>(nz) * spacing / 2; }
    bool contains(float x, float z) const;
    std::size_t count() const;
};

struct Sample {
    float height, dx, dz; // metres, then rise/run along +X and +Z
    float grade() const;
    float directional(Vector2 direction) const; // signed grade along (x,z)
    Vector3 normal() const;
};

class Field {
public:
    Field(Grid grid, std::vector<float> heights, std::span<const streets::Stairway> stairs = {});
    Grid grid() const { return grid_; }
    float minimum() const { return minimum_; }
    float maximum() const { return maximum_; }
    float vertex(int i, int j) const {
        return heights_[static_cast<std::size_t>(j) * static_cast<std::size_t>(grid_.nx + 1) +
                        static_cast<std::size_t>(i)];
    }
    Sample sample(float x, float z) const;
    float ground(float x, float z) const;
    void show_coast(bool active) { coastal_ = active; }
    bool coastal() const { return coastal_; }
    void develop(parcels::Plan plan);
    const parcels::Plan* development() const { return plan_.get(); }
    void build(const streets::District& district, Seed seed);
    void show_buildings(bool active) { occupied_ = active; }
    void show_plants(bool active) { planted_ = active; }
    const vegetation::Planting* plants() const { return architecture() && planted_ ? planting_.get() : nullptr; }
    const buildings::Layout* architecture() const { return occupied_ ? buildings_.get() : nullptr; }
    std::size_t contact_bytes() const {
        return stair_at_.capacity() + stairs_.capacity() * sizeof(streets::Stairway);
    }

private:
    std::shared_ptr<const parcels::Plan> plan_;
    std::shared_ptr<const buildings::Layout> buildings_;
    std::shared_ptr<const vegetation::Planting> planting_;
    bool planted_{true};
    bool occupied_{}, coastal_{};
    Grid grid_;
    std::vector<float> heights_;
    float minimum_, maximum_;
    std::vector<streets::Stairway> stairs_;
    std::vector<std::uint8_t> stair_at_;
};

// A cubic X profile along Z with a smooth rise and fall in amplitude.
struct Curve {
    std::array<float, 4> x;
    float start, peak, end, width, rise;
    float center(float z) const;
};

struct Terrace {
    Vector2 center;
    float radius, blend, elevation;
};

struct Landscape {
    float plain, foot, crest, uplift;
    std::span<const Curve> curves;
    std::span<const Terrace> terraces;
};
extern const Landscape coast;
float relief_noise(Seed seed, float x, float z);
float noise(Seed seed, float x, float z);
Field generate(Seed seed, Grid grid = {}, const Landscape& landscape = coast, float variation = 4);

struct Section {
    std::vector<float> positions, normals;
    std::vector<unsigned short> indices;
};
std::vector<Section> build_sections(const Field& field);
} // namespace terrain

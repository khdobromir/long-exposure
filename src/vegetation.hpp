#pragma once

#include "buildings.hpp"

namespace vegetation {
enum class Kind { broadleaf, deciduous, spire, pine, shrub, hedge, pot, herb };
// The mesh colour alpha is a material tag, not opacity. Keep shaders in sync.
enum class Finish : unsigned char { solid, leaf, flower, bark, autumn_leaf, evergreen_leaf };
constexpr unsigned char tag(Finish finish) { return static_cast<unsigned char>(finish); }
constexpr bool cutout(unsigned char finish) {
    return finish == tag(Finish::leaf) || finish == tag(Finish::flower) ||
           finish == tag(Finish::autumn_leaf) || finish == tag(Finish::evergreen_leaf);
}

// The identity names an offer, independent of acceptance order and leaf colour.
struct Plant {
    std::uint64_t id;
    Vector2 base;
    float ground, height, spread; // height and horizontal radius of the full crown envelope
    Kind kind;
    bool tree() const { return kind <= Kind::pine; }
    float radius() const { return height * .021f; }
    float trunk_height() const { return height * .61f; }
    bool operator==(const Plant&) const = default;
};
struct Planting {
    std::vector<Plant> plants;
    std::vector<std::vector<roads::Id>> bins; // trunk contacts, indexed like the parcel plan
};
Planting place(const terrain::Field& field, const streets::District& district, terrain::Seed seed);
std::vector<buildings::Batch> mesh(std::span<const Plant> plants);
std::vector<buildings::Batch> woodland(std::span<const terrain::Section> land, terrain::Seed seed);
std::vector<unsigned char> shade(std::span<const Plant> plants, terrain::Grid grid);

constexpr int resolution = 256;
std::vector<Color> leaves();
} // namespace vegetation

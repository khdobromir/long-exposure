#pragma once
#include "parcels.hpp"
#include "road_surface.hpp"

namespace parcels {
struct Batch {
    terrain::Section surface;
    std::vector<float> material;
};
struct Meshes {
    std::vector<Batch> terraces, proxies;
    std::vector<Color> mask;
};

float preview_height(const Site& s);
Meshes build_meshes(const Plan& plan, std::vector<terrain::Section>& terrain,
                    std::span<roads::RoadMesh> roads);
} // namespace parcels

#pragma once

#include "parcel_mesh.hpp"
#include "waterfront.hpp"

namespace coast {
struct Region {
    std::vector<terrain::Section> land;
    parcels::Batch port;
    terrain::Section water;
    Vector2 approaches{}, lookout{};
};
Vector2 viewpoint(const terrain::Field& field, const buildings::Layout* layout);
Vector2 approaches(const parcels::Plan* plan);
Region generate(const terrain::Field& district, terrain::Seed seed);
} // namespace coast

#pragma once
#include "buildings.hpp"

namespace buildings {
struct Builder {
    std::vector<Batch>& batches;
    const parcels::Site& site;
    const Building& b;
    bool detailed;

    Vector3 point(float x, float y, float z) const {
        auto p = site.at(x, z);
        return {p.x, site.level + y, p.y};
    }
    // Vertical faces start at bottom left and go up. Repeat the third point for a triangle.
    void quad(Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color, Finish finish = Finish::plain,
              float repeats = 1, float top = -1) const;
};

void enclose(Layout& layout, const terrain::Field& field, const streets::District& district, terrain::Seed seed);
void line_passages(Layout& layout, const terrain::Field& field, const streets::District& district);
void connect_streets(Layout& layout, const terrain::Field& field, const streets::District& district,
                     terrain::Seed seed);
void facades(const Builder& builder);
} // namespace buildings

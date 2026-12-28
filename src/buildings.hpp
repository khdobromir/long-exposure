#pragma once

#include "parcel_mesh.hpp"

namespace buildings {
enum class Family { old_house, detached, hillside, shop, commercial, apartment };
enum class Roof { flat, gable, hip, shed };
constexpr const char* families[]{"Old house", "Detached", "Hillside", "Row shop", "Commercial", "Apartments"};
constexpr const char* roofs[]{"Flat", "Gable", "Hip", "Shed"};

// Distances in the parcel's street frame. Z increases away from the street.
struct Rect {
    float left, front, right, back;
    float width() const { return right - left; }
    float depth() const { return back - front; }
    Rect expand(float e) const { return {left - e, front - e, right + e, back + e}; }
    parcels::Quad corners(const parcels::Site& s) const {
        return {s.at(left, front), s.at(right, front), s.at(right, back), s.at(left, back)};
    }
    bool operator==(const Rect&) const = default;
};

struct Building {
    std::uint64_t site{};
    Family family{};
    int floors{};
    Rect base{}, upper{};
    float first{}, floor{};
    Roof roof{};
    bool across{};
    float eave{}, rise{};
    Rect canopy{}, access{};
    Color plaster{}, siding{}, cap{};
    bool view_gap{};

    float deck() const { return first + static_cast<float>(floors - 1) * floor; }
    Rect cover() const { return upper.expand(eave); }
    float height() const { return deck() + (access.width() > 0 ? 2.45f : rise); }
    bool skirt() const {
        return floors > 1 && base == upper && roof != Roof::flat &&
               (family == Family::old_house || family == Family::shop || family == Family::hillside);
    }
    bool business() const { return family >= Family::shop; }
    float lintel() const { return business() ? 2.85f : 2.36f; }

    // Roof collision encloses the slopes. Keep the space below projections open.
    void solids(auto visit) const {
        if (view_gap) return;
        visit(base, 0.f, first);
        if (canopy.width() > 0) visit(canopy, lintel(), lintel() + .30f);
        if (skirt()) visit(cover(), first - .34f, first);
        if (floors > 1) visit(upper, first, deck());
        visit(cover(), deck(), deck() + rise);
        if (access.width() > 0) visit(access, deck(), height());
    }
};
struct Layout {
    std::vector<Building> lots; // Same order as Plan::sites, including open sites.
    int gaps{}, rim_openings{};
};

Layout compose(const terrain::Field& field, const streets::District& district, terrain::Seed seed);
void shade_pads(std::span<Color> mask, const parcels::Plan& plan, const Layout& layout);
void append(std::vector<parcels::Batch>& batches, const parcels::Site& site, const Building& building);
} // namespace buildings

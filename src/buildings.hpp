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

    // Selected after the sightline trials. The balcony belongs to the first upper floor.
    terrain::Seed seed{};
    std::array<bool, 4> sheltered{};
    Rect balcony{};
    float variation(unsigned channel) const {
        return streets::variation(seed + channel, {static_cast<float>(site >> 32),
                                                   static_cast<float>(static_cast<unsigned>(site))});
    }
    bool awning() const { return family == Family::shop && variation(51) < .75f; }
    float recess() const { return family == Family::apartment ? .86f : .28f; }
    float slab() const { return family == Family::apartment ? .16f : .30f; }
    bool blade() const {
        return (family == Family::shop || family == Family::commercial) && canopy.depth() > .52f &&
               variation(54) < .58f;
    }
    bool tiled() const {
        return roof != Roof::flat && roof != Roof::shed &&
               (family == Family::old_house || family == Family::shop || variation(42) < .64f);
    }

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
    void solids(auto visit, bool detailed_contact = true) const {
        if (view_gap) return;
        visit(base, 0.f, first);
        const float drop = detailed_contact && awning() ? .43f : 0.f;
        if (detailed_contact && blade())
            visit({canopy.left, canopy.front, canopy.left + .18f, canopy.back}, 2.12f, lintel());
        if (canopy.width() > 0) visit(canopy, lintel() - drop, lintel() + .30f);
        if (skirt()) {
            if (drop > 0)
                visit({base.left, cover().front, base.right, base.front}, first - .34f - drop, first - .34f);
            visit(cover(), first - .34f, first);
        }
        if (detailed_contact && balcony.width() > 0) visit(balcony, first - .14f, first + 1.14f);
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
// Stored in the colour alpha byte. Keep in step with architecture.frag.
enum class Finish : unsigned char {
    plain,
    roof,
    wall,
    timber,
    siding,
    concrete,
    tile,
    seam,
    metal,
    glass,
    curtain,
    frosted,
    lattice,
    door,
    shutter,
    display,
    canvas,
    sign,
    condenser,
    entrance,
    blinds,
    privacy,
    blade,
    drain,
    cladding,
    lacquer,
    gable,
    balcony_door,
    massing,
    soffit,
    diamond,
    sunrise,
    banner
};
struct Batch {
    terrain::Section surface;
    std::vector<Color> colors;
    std::vector<float> uv;
};
void append(std::vector<Batch>& batches, const parcels::Site& site, const Building& building,
            bool detailed = true);
} // namespace buildings

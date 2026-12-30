#pragma once

#include "parcel_mesh.hpp"
#include "infrastructure.hpp"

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
    std::array<bool, 2> flush_corner{};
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
// Append only. The shader receives the same ordinal in the colour alpha byte.
enum class Finish : unsigned char {
#include "finishes.inc"
};

// The axis follows the base. Rail openings are visual, with one continuous contact envelope.
struct Boundary {
    Vector2 a, b;
    float low, high, height, half;
    Finish finish;
    Color color;
    int mailbox{}; // Outward side of a gate wall, zero when absent.
};

struct Layout {
    std::vector<Building> lots; // Same order as Plan::sites, including open sites.
    std::vector<Boundary> boundaries;
    std::vector<std::vector<roads::Id>> bins;
    Vector2 lookout{}, approaches{};
    infrastructure::Network utilities;
    int gaps{}, rim_openings{};

    std::span<const roads::Id> nearby_boundaries(const parcels::Plan& plan, Vector2 p) const {
        if (!plan.map.grid.contains(p.x, p.y)) return {};
        return bins[static_cast<roads::Id>(plan.bin(p))];
    }
};

Layout compose(const terrain::Field& field, const streets::District& district, terrain::Seed seed);
void shade_pads(std::span<Color> mask, const parcels::Plan& plan, const Layout& layout);
struct Batch {
    terrain::Section surface;
    std::vector<Color> colors;
    std::vector<float> uv;
};
struct StreetMeshes { std::vector<Batch> hardware, wires; };
StreetMeshes build_utilities(const Layout& town, const parcels::Plan& plan);
std::vector<Batch> build_boundaries(const Layout& layout);
void append(std::vector<Batch>& batches, const parcels::Site& site, const Building& building,
            bool detailed = true);
} // namespace buildings

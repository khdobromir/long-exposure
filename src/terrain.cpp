#include "terrain.hpp"
#include "buildings.hpp"
#include "vegetation.hpp"
#include "waterfront.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace terrain {
bool Grid::contains(float x, float z) const {
    return std::abs(x) <= half_x() && std::abs(z) <= half_z();
}

std::size_t Grid::count() const {
    if (nx < 1 || nz < 1 || nx > 1000000 || nz > 1000000 || !(spacing > 0) ||
        !(half_x() <= 1e7f && half_z() <= 1e7f))
        throw std::invalid_argument("Invalid terrain grid");
    return static_cast<std::size_t>(nx + 1) * static_cast<std::size_t>(nz + 1);
}

float Sample::grade() const {
    return std::hypot(dx, dz);
}
float Sample::directional(Vector2 d) const {
    const float length = std::hypot(d.x, d.y);
    return length > 0 ? dx * (d.x / length) + dz * (d.y / length) : 0;
}
Vector3 Sample::normal() const {
    const float scale = 1 / std::sqrt(dx * dx + dz * dz + 1);
    return {-dx * scale, scale, -dz * scale};
}

Field::Field(Grid grid, std::vector<float> heights, std::span<const streets::Stairway> stairs)
    : grid_(grid), heights_(std::move(heights)), stairs_(stairs.begin(), stairs.end()) {
    if (heights_.size() != grid.count()) throw std::invalid_argument("Wrong terrain sample count");
    if (!stairs.empty()) {
        if (grid.spacing != 1 || stairs.size() > 255) throw std::invalid_argument("Invalid stair grid");
        stair_at_.resize(grid.count());
        for (std::size_t i = 0; i < stairs.size(); ++i) {
            streets::foundation(stairs[i], grid, [&](int k, int j, std::optional<float> bed) {
                const auto index = static_cast<std::size_t>(j) * static_cast<std::size_t>(grid.nx + 1) +
                                   static_cast<std::size_t>(k);
                stair_at_[index] = static_cast<std::uint8_t>(i + 1);
                if (bed) heights_[index] = *bed;
            });
        }
    }
    minimum_ = maximum_ = heights_.front();
    for (float h : heights_) {
        if (!std::isfinite(h)) throw std::invalid_argument("Non-finite terrain");
        minimum_ = std::min(minimum_, h);
        maximum_ = std::max(maximum_, h);
    }
}

Sample Field::sample(float x, float z) const {
    const auto cell = [&](float coordinate, int cells) {
        // Keep the last cell at the positive edge, with fraction one.
        const float extent = static_cast<float>(cells);
        const float u = std::clamp(coordinate / grid_.spacing + extent / 2, 0.f, extent);
        const int base = std::min(static_cast<int>(u), cells - 1);
        return std::pair{base, u - static_cast<float>(base)};
    };
    if (!std::isfinite(x) || !std::isfinite(z)) throw std::invalid_argument("Non-finite position");
    auto [i, u] = cell(x, grid_.nx);
    auto [j, v] = cell(z, grid_.nz);
    const float b = vertex(i + 1, j), c = vertex(i, j + 1);
    if (u + v <= 1) {
        const float a = vertex(i, j);
        return {a + u * (b - a) + v * (c - a), (b - a) / grid_.spacing, (c - a) / grid_.spacing};
    }
    const float d = vertex(i + 1, j + 1);
    return {d + (1 - u) * (c - d) + (1 - v) * (b - d), (d - c) / grid_.spacing, (d - b) / grid_.spacing};
}

void Field::develop(parcels::Plan plan) {
    plan_ = std::make_shared<const parcels::Plan>(std::move(plan));
    buildings_.reset();
    planting_.reset();
}

void Field::build(const streets::District& district, Seed seed) {
    if (!plan_) throw std::logic_error("Buildings need developed sites");
    buildings_ = std::make_shared<const buildings::Layout>(buildings::compose(*this, district, seed));
    occupied_ = true;
    planting_ = std::make_shared<const vegetation::Planting>(vegetation::place(*this, district, seed));
}

float Field::ground(float x, float z) const {
    const float h = sample(x, z).height;
    if (!grid_.contains(x, z)) {
        if (coastal_ && z < -grid_.half_z() && std::abs(x) <= grid_.half_x())
            return z >= ::coast::quay(x) ? ::coast::deck : ::coast::sea;
        return h;
    }
    if (plan_) {
        if (auto site = plan_->platform({x, z})) {
            const auto v = site->local({x, z});
            return site->contact(v.x, v.y);
        }
    }
    if (stair_at_.empty()) return h;
    const auto i = static_cast<std::size_t>(x + grid_.half_x()),
               j = static_cast<std::size_t>(z + grid_.half_z());
    const auto id = stair_at_[j * static_cast<std::size_t>(grid_.nx + 1) + i];
    if (!id) return h;
    const auto& stair = stairs_[id - 1];
    const auto v = Vector2{x, z} - stair.start;
    const float s = Vector2DotProduct(v, stair.axis);
    const float side = std::abs(v.x * stair.axis.y - v.y * stair.axis.x) - 0.5f * stair.width;
    const float outside = std::max({-s - stair.pad, s - stair.run() - stair.pad, side});
    return std::lerp(stair.height(s), h, std::clamp(outside / 0.65f, 0.f, 1.f));
}

namespace {
float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

// Stateless lattice values. Unsigned arithmetic wraps modulo 2^32.
float lattice(Seed seed, int x, int z) {
    Seed n = seed ^ (static_cast<Seed>(x) * 0x9e3779b9u) ^ (static_cast<Seed>(z) * 0x85ebca6bu);
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return static_cast<float>((n ^ (n >> 16)) >> 8) / 8388608.f - 1;
}

float interpolate(Seed seed, float x, float z, auto mix) {
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(z));
    const float u = smooth(x - static_cast<float>(i)), v = smooth(z - static_cast<float>(j));
    return mix(mix(lattice(seed, i, j), lattice(seed, i + 1, j), u),
               mix(lattice(seed, i, j + 1), lattice(seed, i + 1, j + 1), u), v);
}
} // namespace

float noise(Seed seed, float x, float z) {
    return interpolate(seed, x, z, [](float a, float b, float t) { return std::lerp(a, b, t); });
}

// Regional relief never feeds routing. Its bounded values and weights allow a
// single interpolation formula across zero without changing district rounding.
float relief_noise(Seed seed, float x, float z) {
    return interpolate(seed, x, z, [](float a, float b, float t) { return (1 - t) * a + t * b; });
}

float Curve::center(float z) const {
    const float t = std::clamp((z - start) / (end - start), 0.f, 1.f), s = 1 - t;
    return s * s * s * x[0] + 3 * s * s * t * x[1] + 3 * s * t * t * x[2] + t * t * t * x[3];
}

Field generate(Seed seed, Grid grid, const Landscape& land, float variation) {
    if (!(land.foot < land.crest)) throw std::invalid_argument("Invalid ascent");
    for (auto c : land.curves)
        if (!(c.start < c.peak && c.peak < c.end && c.width > 0))
            throw std::invalid_argument("Invalid curve");
    for (auto t : land.terraces)
        if (!(t.radius >= 0 && t.blend > 0)) throw std::invalid_argument("Invalid terrace");
    std::vector<float> heights;
    heights.reserve(grid.count());
    struct Band {
        float center, width, rise;
    };
    std::vector<Band> bands(land.curves.size());
    for (int j = 0; j <= grid.nz; ++j) {
        const float z = static_cast<float>(j) * grid.spacing - grid.half_z();
        const float base = land.plain + land.uplift * smooth((z - land.foot) / (land.crest - land.foot));
        for (std::size_t k = 0; k < bands.size(); ++k) {
            const auto& c = land.curves[k];
            const float taper =
                smooth((z - c.start) / (c.peak - c.start)) * smooth((c.end - z) / (c.end - c.peak));
            bands[k] = {c.center(z), c.width, c.rise * taper};
        }
        for (int i = 0; i <= grid.nx; ++i) {
            const float x = static_cast<float>(i) * grid.spacing - grid.half_x();
            float h = base;
            for (auto band : bands)
                h += band.rise * smooth(1 - std::abs(x - band.center) / band.width);
            const float detail =
                0.73f * noise(seed, x / 71, z / 71) +
                0.27f * noise(seed ^ 0xa511e9b3u, (4 * x + 3 * z) / 165, (4 * z - 3 * x) / 165);
            // Protect the plain and ease variation in across the foothills.
            h = land.plain + smooth((z - land.foot) / 65) * (h - land.plain + variation * detail);
            for (auto t : land.terraces) {
                const float dx = x - t.center.x, dz = z - t.center.y;
                h = std::lerp(t.elevation, h, smooth((std::sqrt(dx * dx + dz * dz) - t.radius) / t.blend));
            }
            heights.push_back(h);
        }
    }
    return Field(grid, std::move(heights));
}
} // namespace terrain

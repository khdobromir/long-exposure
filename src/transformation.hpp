#pragma once

#include "buildings.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace transformation {

enum class Kind { dormer, roof_louvers, balcony_lattice, shop_canopy };
constexpr const char* names[]{"Roof dormer", "Roof louvers", "Balcony lattice", "Shop canopy"};

struct Feature {
    std::uint64_t site{};
    Kind kind{};
    Vector3 center{}; // actual feature centre, metres
    Vector2 origin{}, tangent{}, inward{};
    buildings::Rect envelope{};
    float base_level{}, low{}, high{}; // exact conservative building contact volume
    double period{}, offset{}, elapsed{}; // seconds; per-site local clock
    float progress{}; // the current ease-in/out geometry position
    std::size_t first{}, count{}; // contiguous triangle vertices

    [[nodiscard]] bool contains(Vector3 position, float tolerance=.002f) const noexcept;
};

struct Vertex {
    Vector3 rest{}, alternate{}, rest_normal{}, alternate_normal{};
    Vector2 uv{};
    Color color{}; // alpha is the existing architecture Finish
    std::uint32_t feature{};
};

struct Pose {
    Vector3 position{}, normal{};
};

class System {
public:
    // Repeated visibility/scene changes are not new city seeds. A missing
    // architecture is a no-op; on same-seed rebuild preserve matching clocks.
    bool sync(const terrain::Field& field, terrain::Seed seed);
    bool sync(const parcels::Plan& plan, const buildings::Layout& layout, terrain::Seed seed);
    void update(float seconds, Vector3 observer, bool focused) noexcept;
    // Reproducible comparison only: all local clocks seek to the same elapsed
    // seconds, retaining their independent phase and period.
    void set_elapsed(double seconds) noexcept;
    [[nodiscard]] bool save(const std::filesystem::path& path) const;
    [[nodiscard]] bool load(const std::filesystem::path& path);

    [[nodiscard]] std::span<const Feature> features() const noexcept { return features_; }
    [[nodiscard]] std::span<const Vertex> vertices() const noexcept { return vertices_; }
    [[nodiscard]] std::uint64_t geometry_revision() const noexcept { return geometry_revision_; }
    [[nodiscard]] std::uint64_t pose_revision() const noexcept { return pose_revision_; }
    [[nodiscard]] const Feature* nearest(Vector3 position) const noexcept;
    [[nodiscard]] static Pose pose(const Vertex& vertex, float progress) noexcept;
    [[nodiscard]] static float pace(float distance) noexcept;

private:
    std::vector<Feature> features_;
    std::vector<Vertex> vertices_;
    terrain::Seed seed_{};
    bool initialized_{};
    std::uint64_t geometry_revision_{}, pose_revision_{};
};

} // namespace transformation

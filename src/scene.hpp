#pragma once

#include "scene_state.hpp"
#include "transformation_render.hpp"
#include "lighting.hpp"
#include "district.hpp"
#include "road_surface.hpp"
#include "options.hpp"
#include "streets.hpp"
#include "buildings.hpp"

#include <optional>
#include <array>
#include <cstdint>

#include <raylib.h>

class ReferenceScene {
public:
    ReferenceScene();
    ~ReferenceScene();
    ReferenceScene(const ReferenceScene&) = delete;
    ReferenceScene& operator=(const ReferenceScene&) = delete;

    [[nodiscard]] bool valid() const;
    void draw(SceneState state) const;

private:
    Shader shader_{};
};

class CityScene {
public:
    explicit CityScene(const district::District& city);
    ~CityScene();
    CityScene(const CityScene&) = delete;
    CityScene& operator=(const CityScene&) = delete;

    [[nodiscard]] bool valid() const;
    [[nodiscard]] int triangles() const { return mesh_.triangleCount; }
    void draw(const View& view) const;

private:
    Mesh mesh_{};
    Material material_{};
    int eye_location_{};
};

namespace climate { class System; }
namespace life { class System; class Renderer; }
namespace transformation { class Renderer; }

enum class TerrainMode { shaded, elevation, slope, normals };

enum class RoadMode {
    final,
    classes,
    graph,
    anchors,
    raw,
    refined,
    grade,
    earthwork,
    orientation,
    suitability,
    pedestrian,
    landings,
    savings,
    count
};

enum class ParcelMode { off, blocks, sites, access, levels, earthwork, walls, rejected, count };

struct TerrainDisplay {
    TerrainMode mode{};
    bool contours{}, features{};
    RoadMode road{};
    ParcelMode parcel{};
    float water_seconds{};
    const climate::System* weather{}; // optional local precipitation and regional weather lighting
    const ::life::System* life{};
    const ::life::Renderer* life_renderer{};
    const transformation::Renderer* transformations{};
};

struct TerrainTimings {
    double generation{}, construction{}, upload{}, integration{}, road_mesh{}, regional{},
        total{}; // elapsed milliseconds
};

class TerrainScene {
public:
    explicit TerrainScene(Scene scene = Scene::terrain);
    ~TerrainScene();
    TerrainScene(const TerrainScene&) = delete;
    TerrainScene& operator=(const TerrainScene&) = delete;

    [[nodiscard]] bool rebuild(terrain::Seed seed);
    [[nodiscard]] terrain::Seed seed() const { return seed_; }
    [[nodiscard]] const terrain::Field& field() const { return comparing_ ? *original_ : *field_; }
    [[nodiscard]] const roads::Network* streets() const { return network_ ? &*network_ : nullptr; }
    [[nodiscard]] const streets::District* district() const { return local_ ? &*local_ : nullptr; }
    [[nodiscard]] const roads::Graph& graph() const { return local_ ? local_->graph : network_->graph; }
    [[nodiscard]] bool primary_only() const { return primary_only_; }
    [[nodiscard]] bool toggle_primary();
    [[nodiscard]] bool toggle_parcels();
    bool built_scene() const { return scene_ == Scene::buildings || scene_ == Scene::coast; }
    bool parcel_scene() const { return scene_ == Scene::parcels || built_scene(); }
    void toggle_coast();
    void toggle_plants();
    std::size_t plant_sections() const {
        return field().plants() ? plants_.size() + (field().coastal() ? woodland_.size() : 0) : 0;
    }
    Vector2 lookout() const { return lookout_; }
    Vector2 approaches() const { return approaches_; }
    int landscape_triangles() const { return landscape_triangles_; }
    int water_triangles() const { return water_.empty() ? 0 : water_.front().mesh.triangleCount; }
    bool preview() const { return preview_ && field().development(); }
    void toggle_preview();
    void toggle_buildings();
    void toggle_detail() {
        if (field().architecture()) detailed_ = !detailed_;
    }
    bool detailed() const { return detailed_; }
    [[nodiscard]] int road_triangles() const { return road_triangles_; }
    [[nodiscard]] int components() const { return components_; }
    [[nodiscard]] bool comparing() const { return comparing_; }
    [[nodiscard]] bool compare();
    [[nodiscard]] Observer spawn() const;
    [[nodiscard]] int sections() const {
        return static_cast<int>(comparing_
                                    ? comparison_.size()
                                    : (field().coastal() ? landscape_.size() + water_.size() : 0) +
                                          plant_sections() + meshes_.size() + streets_.size() + steps_.size() +
                                          sites_.size() +
                                          (preview() ? proxies_.size()
                                           : field().architecture()
                                               ? boundaries_.size() + hardware_.size() + wires_.size() +
                                                     (detailed_ ? buildings_ : massing_).size()
                                               : 0));
    }
    [[nodiscard]] int triangles() const {
        if (comparing_) return 2 * field().grid().nx * field().grid().nz;
        int total = triangles_;
        if (field().coastal()) total += landscape_triangles_ + water_triangles();
        if (field().plants()) total += plant_triangles_ + (field().coastal() ? woodland_triangles_ : 0);
        if (preview()) total += proxy_triangles_;
        if (field().architecture()) total += detailed_ ? building_triangles_ : massing_triangles_;
        return total;
    }
    [[nodiscard]] TerrainTimings timings() const { return timings_; }
    // Refresh cached shadow geometry before rendering into an external photo target.
    // Call before BeginTextureMode; draw() handles the ordinary screen path internally.
    void prepare_photo(const View& view, const Lighting& lighting,
                       const transformation::Renderer* transformations = nullptr,
                       bool first_sample = true) const;
    void draw(const View& view, TerrainDisplay display, const Lighting& lighting = {}) const;

private:
    struct Part {
        Mesh mesh{};
        BoundingBox bounds{};
        std::vector<unsigned short> indices;
        Part() = default;
        Part(const Part&) = delete;
        Part& operator=(const Part&) = delete;
        ~Part();
        bool upload(terrain::Section& data, roads::RoadMesh* road = nullptr, float* attributes = nullptr,
                    buildings::Batch* architecture = nullptr);
    };

    static constexpr int weather_grid_side = 7;
    using WeatherGrid = std::array<Vector4, weather_grid_side * weather_grid_side>;
    mutable WeatherGrid weather_grid_{};
    mutable double grid_seconds_{-1.0}, grid_season_{-1.0};
    mutable std::uint32_t grid_seed_{};
    struct Illumination {
        Shader shader{};
        std::array<int, 7> colors{};
        int weather{-1}, fog{-1}, time{-1}, exposure{-1}, blossom{-1}, region{-1}, cells{-1},
            shadow_enabled{-1}, shadow_transform{-1};
        void bind(Shader source);
        void apply(const Lighting& light, const WeatherGrid& grid, bool regional,
                   Matrix shadow_matrix, bool shadows) const;
    };
    void update_shadows(const View& view, const Lighting& lighting,
                        const transformation::Renderer* transformations, bool first_sample) const;
    static constexpr int shadow_resolution = 2048;
    RenderTexture2D shadow_target_{};
    Material shadow_material_{};
    int shadow_cutout_{-1};
    mutable Matrix shadow_transform_{};
    mutable Vector3 cached_sun_{};
    mutable Vector2 cached_center_{};
    mutable bool shadow_ready_{};
    mutable unsigned cached_layers_{};
    mutable const transformation::Renderer* cached_transforms_{};
    mutable std::uint64_t cached_transform_revision_{};
    mutable transformation::ShadowPose cached_pose_;
    Illumination terrain_light_, building_light_, foliage_light_, wire_light_, sea_light_, sky_light_;
    int sky_eye_{-1};

    static bool upload_original(const terrain::Field& field, std::vector<Part>& parts);
    Material material_{};
    Material architecture_{};
    bool detailed_{true};
    int building_eye_{-1}, building_coast_{-1}, massing_triangles_{};
    std::vector<Part> massing_, boundaries_;
    Material foliage_{};
    bool bare_{};
    int planted_{-1}, foliage_eye_{-1}, foliage_coast_{-1}, plant_triangles_{}, woodland_triangles_{};
    std::vector<Part> plants_, woodland_;
    Material wire_{};
    int wire_eye_{-1}, wire_coast_{-1}, viewport_{-1};
    std::vector<Part> hardware_, wires_;
    Material sea_{};
    Shader sky_{};
    int sea_eye_{-1}, time_{-1}, sky_forward_{-1}, sky_right_{-1}, sky_up_{-1};
    int coastal_{-1}, crossings_{-1}, landscape_triangles_{};
    Vector2 approaches_{}, lookout_{};
    bool district_only_{};
    std::vector<Part> landscape_, water_;
    Scene scene_;
    bool primary_only_{}, comparing_{}, streets_only_{}, preview_{}, plots_only_{};
    int road_mode_{-1}, parcel_mode_{-1};
    int eye_{-1}, mode_{-1}, contours_{-1}, range_{-1};
    std::optional<terrain::Field> field_, original_;
    std::optional<roads::Network> network_;
    std::optional<streets::District> local_;
    std::vector<Part> meshes_, streets_, steps_, comparison_, sites_, proxies_, buildings_;
    terrain::Seed seed_{};
    int triangles_{}, road_triangles_{}, proxy_triangles_{}, building_triangles_{}, components_{};
    TerrainTimings timings_;
};

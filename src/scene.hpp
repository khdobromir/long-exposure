#pragma once

#include "scene_state.hpp"
#include "district.hpp"
#include "road_surface.hpp"

#include <optional>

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

enum class TerrainMode { shaded, elevation, slope, normals };

enum class RoadMode { final, classes, graph, anchors, raw, refined, grade, earthwork, count };

struct TerrainDisplay {
    TerrainMode mode{};
    bool contours{}, features{};
    RoadMode road{};
};

struct TerrainTimings {
    double generation{}, construction{}, upload{}, integration{}, road_mesh{},
        total{}; // elapsed milliseconds
};

class TerrainScene {
public:
    explicit TerrainScene(bool with_roads = false);
    ~TerrainScene();
    TerrainScene(const TerrainScene&) = delete;
    TerrainScene& operator=(const TerrainScene&) = delete;

    [[nodiscard]] bool rebuild(terrain::Seed seed);
    [[nodiscard]] terrain::Seed seed() const { return seed_; }
    [[nodiscard]] const terrain::Field& field() const { return comparing_ ? *original_ : *field_; }
    [[nodiscard]] const roads::Network* streets() const { return network_ ? &*network_ : nullptr; }
    [[nodiscard]] int road_triangles() const { return road_triangles_; }
    [[nodiscard]] int components() const { return components_; }
    [[nodiscard]] bool comparing() const { return comparing_; }
    [[nodiscard]] bool compare();
    [[nodiscard]] Observer spawn() const;
    [[nodiscard]] int sections() const {
        return static_cast<int>(meshes_.size() + (comparing_ ? 0 : streets_.size()));
    }
    [[nodiscard]] int triangles() const { return triangles_; }
    [[nodiscard]] TerrainTimings timings() const { return timings_; }
    void draw(const View& view, TerrainDisplay display) const;

private:
    struct Part {
        Mesh mesh{};
        std::vector<unsigned short> indices;
        Part() = default;
        Part(const Part&) = delete;
        Part& operator=(const Part&) = delete;
        ~Part();
        bool upload(terrain::Section& data, roads::RoadMesh* road = nullptr);
    };

    static bool upload_original(const terrain::Field& field, std::vector<Part>& parts);
    Material material_{};
    bool with_roads_{}, comparing_{};
    int road_mode_{-1};
    int eye_{-1}, mode_{-1}, contours_{-1}, range_{-1};
    std::optional<terrain::Field> field_, original_;
    std::optional<roads::Network> network_;
    std::vector<Part> meshes_, streets_, comparison_;
    terrain::Seed seed_{};
    int triangles_{}, road_triangles_{}, components_{};
    TerrainTimings timings_;
};

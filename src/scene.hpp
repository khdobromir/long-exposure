#pragma once

#include "scene_state.hpp"
#include "district.hpp"
#include "terrain.hpp"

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

struct TerrainDisplay {
    TerrainMode mode{};
    bool contours{}, features{};
};

struct TerrainTimings {
    double generation{}, construction{}, upload{}; // elapsed milliseconds
};

class TerrainScene {
public:
    TerrainScene();
    ~TerrainScene();
    TerrainScene(const TerrainScene&) = delete;
    TerrainScene& operator=(const TerrainScene&) = delete;

    [[nodiscard]] bool rebuild(terrain::Seed seed);
    [[nodiscard]] terrain::Seed seed() const { return seed_; }
    [[nodiscard]] const terrain::Field& field() const { return *field_; }
    [[nodiscard]] int sections() const { return static_cast<int>(meshes_.size()); }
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
        bool upload(terrain::Section& data);
    };

    Material material_{};
    int eye_{-1}, mode_{-1}, contours_{-1}, range_{-1};
    std::optional<terrain::Field> field_;
    std::vector<Part> meshes_;
    terrain::Seed seed_{};
    int triangles_{};
    TerrainTimings timings_;
};

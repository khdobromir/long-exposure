#pragma once

#include "r3d_frame.hpp"
#include "r3d_life.hpp"
#include "region.hpp"
#include "buildings.hpp"

struct TerrainDisplay;

namespace coastal {
class City {
  public:
    City() = default;
    ~City();
    City(const City&) = delete;
    City& operator=(const City&) = delete;

    enum Layer {
        ground,
        road,
        stair,
        terrace,
        port,
        shore,
        sea,
        buildings,
        volumes,
        fixtures,
        foliage,
        woods
    };
    bool add(Layer layer, const terrain::Section&, const roads::RoadMesh* = nullptr,
             const float* extra = nullptr, const ::buildings::Batch* = nullptr);
    bool finish(Vector2 crossings);
    void draw(Frame&, const View&, const TerrainDisplay&, const Lighting&, bool detailed, bool plants,
              Texture region, Texture leaf, Texture mask, Texture shade);

  private:
    struct Part {
        R3D_Mesh mesh;
        Layer layer;
    };
    struct Lamp {
        Vector3 center, normal;
        float power;
        bool pole;
    };
    std::vector<Part> parts_;
    std::vector<Lamp> lamps_;
    std::vector<Vector4> metadata_;
    Texture lookup_{};
    R3D_SurfaceShader *ground_{}, *facade_{}, *leaf_{}, *sea_{};
    R3D_SkyShader* sky_shader_{};
    R3D_Cubemap sky_{};
    R3D_AmbientMap reflections_{};
    R3D_ShadowMap shadow_{};
    R3D_Probe probe_{};
    R3D_Mesh dynamic_{};
    std::uint64_t revision_{};
    Actors actors_;
    float sky_clock_{-100};
    Vector3 sun_{};
    std::string_view mode_{"play"};
};
} // namespace coastal

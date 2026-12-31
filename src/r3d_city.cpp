#include "r3d_city.hpp"
#include "profiling.hpp"
#include "scene.hpp"

#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace coastal {
namespace {
constexpr int row = 512;

Vector3 point(const std::vector<float>& data, std::size_t i) {
    return {data[i * 3], data[i * 3 + 1], data[i * 3 + 2]};
}

Color rgb(Vector3 v) {
    const auto channel = [](float x) { return static_cast<unsigned char>(Clamp(x, 0, 1) * 255 + .5f); };
    return {channel(v.x), channel(v.y), channel(v.z), 255};
}

std::string asset(const char* file) {
    return (std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders" / file).string();
}
} // namespace

City::~City() {
    if (dynamic_.vertexCount) R3D_UnloadMesh(dynamic_);
    for (auto part : parts_) R3D_UnloadMesh(part.mesh);
    if (lookup_.id) UnloadTexture(lookup_);
    if (sky_.texture) R3D_UnloadCubemap(sky_);
    if (reflections_.flags) R3D_UnloadAmbientMap(reflections_);
    if (sky_shader_) R3D_UnloadSkyShader(sky_shader_);
    if (R3D_IsShadowMapValid(shadow_)) R3D_UnloadShadowMap(shadow_);
    if (R3D_IsProbeValid(probe_)) R3D_UnloadProbe(probe_);
    for (auto* shader : {ground_, facade_, leaf_, sea_})
        if (shader) R3D_UnloadSurfaceShader(shader);
}

bool City::add(Layer layer, const terrain::Section& src, const roads::RoadMesh* streets, const float* extra,
               const ::buildings::Batch* batch) {
    if (src.indices.empty()) return true;
    const auto size = src.positions.size() / 3;
    std::vector<R3D_Vertex> vertices(size);
    std::vector<std::uint32_t> indices(src.indices.begin(), src.indices.end());
    using ::buildings::Finish;
    std::size_t end = 0;
    for (std::size_t i = 0; i < size; ++i) {
        const auto p = point(src.positions, i);
        auto n = point(src.normals, i);
        Vector2 uv{};
        Color color = WHITE;
        if (batch) {
            color = batch->colors[i];
            uv = {batch->uv[2 * i], batch->uv[2 * i + 1]};
            if (layer == buildings || layer == fixtures) {
                if (i >= end && i + 3 < size) {
                    const auto finish = static_cast<Finish>(color.a);
                    const bool pole = layer == fixtures && color.r == 237 && color.g == 230 && color.b == 200;
                    const auto diagonal = point(src.positions, i + 2) - p;
                    const bool shop = finish == Finish::glass && std::abs(diagonal.y) > 2.25f;
                    if (pole || shop || finish == Finish::display || finish == Finish::signboard) {
                        end = i + 4;
                        if (!pole || n.y < -.9f) {
                            const float width = std::hypot(diagonal.x, diagonal.z);
                            const float power = pole                          ? 4.5f
                                                : finish == Finish::signboard ? .55f
                                                                              : std::min(width, 3.f) * 1.1f;
                            lamps_.push_back({p + diagonal * .5f, n, power, pole});
                        }
                        if (pole || shop) color.a = static_cast<unsigned char>(pole ? 40 : 39);
                    }
                } else if (i < end)
                    color.a = vertices[i - 1].color.a;
            }
        } else if (streets || extra) {
            // The one half-float UV pair addresses full precision per-vertex corridor data.
            const auto key = metadata_.size() / 2;
            if (key >= row * 2048) return false;
            uv = {static_cast<float>(key % row), static_cast<float>(key / row)};
            const auto* d = streets ? streets->bands.data() + 4 * i : extra + 4 * i;
            metadata_.push_back({d[0], d[1], d[2], d[3]});
            if (streets) {
                const auto* m = streets->minor.data() + 4 * i;
                color = {m[0], m[1], m[2], m[3]};
                metadata_.push_back({streets->paint[i * 2], streets->paint[i * 2 + 1],
                                     streets->grading[i * 2], streets->grading[i * 2 + 1]});
            } else
                metadata_.push_back({});
        } else if (layer == stair)
            uv.x = static_cast<float>(i % 4 / 2);
        else if (layer == sea) {
            uv = {n.x, n.y};
            color.r = static_cast<unsigned char>(Clamp(n.z, 0, 1) * 255);
            n = {0, 1, 0};
        }
        const auto tangent = Vector3Normalize(
            Vector3CrossProduct(n, std::abs(n.y) > .9f ? Vector3{0, 0, 1} : Vector3{0, 1, 0}));
        vertices[i] = R3D_MakeVertex(p, uv, n, {tangent.x, tangent.y, tangent.z, 1}, color);
    }
    const int nv = static_cast<int>(size), ni = static_cast<int>(indices.size());
    parts_.push_back({{}, layer});
    auto& mesh = parts_.back().mesh;
    mesh = R3D_LoadMesh(R3D_PRIMITIVE_TRIANGLES, {vertices.data(), indices.data(), nv, ni, nv, ni}, nullptr);
    if (layer == sea || layer == shore || layer == woods) mesh.shadowCastMode = R3D_SHADOW_CAST_DISABLED;
    return R3D_IsMeshValid(mesh);
}

bool City::finish(Vector2 crossings) {
    if (auto* mode = std::getenv("LE_R3D_MODE")) mode_ = mode;
    auto height = (metadata_.size() + row * 2 - 1) / (row * 2);
    metadata_.resize(row * 2 * height);
    lookup_ = LoadTextureFromImage(
        {metadata_.data(), row * 2, static_cast<int>(height), 1, PIXELFORMAT_UNCOMPRESSED_R32G32B32A32});
    std::size_t bytes = metadata_.size() * sizeof(Vector4);
    for (auto part : parts_)
        bytes += sizeof(R3D_Vertex) * static_cast<unsigned>(part.mesh.vertexCount) +
                 sizeof(std::uint32_t) * static_cast<unsigned>(part.mesh.indexCount);
    TraceLog(LOG_INFO, "R3D district %d parts, %d lights, %zu bytes of mesh and lookup data",
             static_cast<int>(parts_.size()), static_cast<int>(lamps_.size()), bytes);
    std::vector<Vector4>().swap(metadata_);
    ground_ = R3D_LoadSurfaceShader(asset("r3d_ground.glsl").c_str());
    facade_ = R3D_LoadSurfaceShader(asset("r3d_facade.glsl").c_str());
    leaf_ = R3D_LoadSurfaceShader(asset("r3d_leaf.glsl").c_str());
    sea_ = R3D_LoadSurfaceShader(asset("r3d_water.glsl").c_str());
    sky_shader_ = R3D_LoadSkyShader(asset("r3d_sky.glsl").c_str());
    if (!ground_ || !facade_ || !leaf_ || !sea_ || !sky_shader_ || !lookup_.id) return false;
    R3D_SetSurfaceShaderSampler(ground_, "uData", lookup_);
    R3D_SetSurfaceShaderUniform(ground_, "uCrossings", &crossings);
    shadow_ = R3D_LoadShadowMap(R3D_LIGHT_DIR, 2048);
    shadow_.softness = .11f;
    if (mode_ == "probe" || mode_ == "max") {
        // The probe covers the avenue. Keep moving actors out of the cached reflection.
        probe_ = R3D_LoadProbe(R3D_AMBIENT_REFLECTION, {5, 5, -171}, {65, 17, 25});
        probe_.cullMask = R3D_LAYER_01;
        probe_.blend = 8;
        probe_.energy = mode_ == "max" ? .48f : 1.f;
    }
    return R3D_IsShadowMapValid(shadow_);
}

void City::draw(Frame& frame, const View& view, const TerrainDisplay& display, const Lighting& light,
                bool detailed, bool plants, Texture region, Texture leaf, Texture mask, Texture shade) {
    const bool photo = rlGetActiveFramebuffer() != 0;
    const bool high = mode_ == "max";
    const bool play = mode_ == "play" || mode_ == "scale";
    const bool ibl = high || play || mode_ == "ibl";
    auto& env = *R3D_GetEnvironment(nullptr);
    const auto t =
        Clamp((.53f - Vector3DotProduct(light.sky_horizon, {.2126f, .7152f, .0722f})) / .36f, 0, 1);
    const float night = t * t * (3 - 2 * t);
    const int regional = region.id != 0;
    const Vector4 weather{light.cloud_cover, 0, light.wetness, light.snow};
    for (auto* shader : {ground_, facade_, leaf_}) {
        R3D_SetSurfaceShaderUniform(shader, "uWeather", &weather);
        R3D_SetSurfaceShaderUniform(shader, "uRegional", &regional);
        R3D_SetSurfaceShaderSampler(shader, "uRegion", region);
    }
    const int planted = plants;
    R3D_SetSurfaceShaderUniform(ground_, "uPlanted", &planted);
    R3D_SetSurfaceShaderSampler(ground_, "uMask", mask);
    R3D_SetSurfaceShaderSampler(ground_, "uShade", shade);
    R3D_SetSurfaceShaderUniform(facade_, "uNight", &night);
    R3D_SetSurfaceShaderUniform(leaf_, "uTint", &light.foliage_tint);
    R3D_SetSurfaceShaderUniform(leaf_, "uBlossom", &light.blossom);
    R3D_SetSurfaceShaderSampler(leaf_, "uLeaves", leaf);
    R3D_SetSurfaceShaderUniform(sea_, "uSeconds", &display.water_seconds);
    R3D_SetSurfaceShaderUniform(sea_, "uWind", &light.wind);
    const bool relight = Vector3Distance(sun_, light.sun_direction) > .012f;
    if (std::abs(sky_clock_ - light.cloud_seconds) >= 1 || relight) {
        LE_GPU_ZONE("R3D environment map");
        sky_clock_ = light.cloud_seconds;
        sun_ = light.sun_direction;
        R3D_SetSkyShaderUniform(sky_shader_, "uSun", &sun_);
        R3D_SetSkyShaderUniform(sky_shader_, "uZenith", &light.sky_zenith);
        R3D_SetSkyShaderUniform(sky_shader_, "uHorizon", &light.sky_horizon);
        R3D_SetSkyShaderUniform(sky_shader_, "uCloud", &light.cloud_cover);
        R3D_SetSkyShaderUniform(sky_shader_, "uLight", &light.sunlight);
        R3D_SetSkyShaderUniform(sky_shader_, "uSeconds", &sky_clock_);
        if (!sky_.texture)
            sky_ = R3D_GenCustomSky(high ? 512 : 256, sky_shader_);
        else
            R3D_UpdateCustomSky(&sky_, sky_shader_);
        if (ibl) {
            if (!reflections_.flags)
                reflections_ = R3D_GenAmbientMap(sky_, R3D_AMBIENT_REFLECTION);
            else
                R3D_UpdateAmbientMap(reflections_, sky_);
        }
    }
    env.background.sky = sky_;
    env.background.energy = 1.f + night * 1.25f;
    env.ambient.map = reflections_;
    auto ambient = light.ambient * Vector3{.74f, .79f, 1.13f};
    env.ambient.color = rgb({std::sqrt(ambient.x), std::sqrt(ambient.y), std::sqrt(ambient.z)});
    env.ambient.energy = 1.15f;
    env.fog.mode = R3D_FOG_EXP;
    env.fog.density = light.fog_density;
    env.fog.skyAffect = 0;
    env.fog.color = rgb(light.fog_color);
    env.ssao.enabled = high || mode_ == "ao";
    env.ssao.radius = .8f;
    env.ssao.intensity = .78f;
    env.ssr.enabled = high || mode_ == "ssr";
    env.ssr.thickness = .16f;
    env.ssr.edgeFade = .15f;
    env.ssgi.enabled = mode_ == "gi";
    env.volumetricFog.enabled = mode_ == "volume";
    env.volumetricFog.scatteringDensity = .002f;
    env.volumetricFog.absorptionDensity = .001f;
    env.dof.mode = mode_ == "lens" && !photo ? R3D_DOF_ENABLED : R3D_DOF_DISABLED;
    env.dof.focusPoint = 14;
    env.dof.maxBlurSize = 3;
    env.bloom.mode = !photo && (high || play || mode_ == "bloom") ? R3D_BLOOM_ADDITIVE : R3D_BLOOM_DISABLED;
    env.bloom.threshold = .92f;
    env.bloom.intensity = .095f;
    env.tonemap.mode = mode_ == "film" ? R3D_TONEMAP_AGX : R3D_TONEMAP_REINHARD;
    env.tonemap.white = 4;
    env.tonemap.exposure = 1.15f;
    env.colorGrading.saturation = 1.06f;
    const bool scale = mode_ == "scale" && !photo;
    R3D_SetRenderSize(nullptr, scale ? GetRenderWidth() * 2 / 3 : 0, scale ? GetRenderHeight() * 2 / 3 : 0);
    R3D_SetUpscaleMode(nullptr, R3D_UPSCALE_LINEAR);
    R3D_SetAntiAliasingMode(nullptr, photo  ? R3D_ANTI_ALIASING_MODE_NONE
                                     : high ? R3D_ANTI_ALIASING_MODE_SMAA
                                     : play ? R3D_ANTI_ALIASING_MODE_FXAA
                                            : R3D_ANTI_ALIASING_MODE_NONE);
    auto camera = R3D_CameraFromRL(
        {view.position, view.position + view.direction(), {0, 1, 0}, view.fov, CAMERA_PERSPECTIVE});
    camera.nearPlane = std::clamp((view.position.y - 80.) * .04, .18, 4.);
    camera.farPlane = 11000;
    const auto* changes = detailed ? display.transformations : nullptr;
    if (changes && changes->triangles() && changes->revision() != revision_) {
        const auto& vertices = changes->packed();
        const int count = static_cast<int>(vertices.size());
        R3D_MeshData update{const_cast<R3D_Vertex*>(vertices.data()), nullptr, count, 0, count, 0};
        if (!dynamic_.vertexCount)
            dynamic_ = R3D_LoadMesh(R3D_PRIMITIVE_TRIANGLES, update, nullptr);
        else if (!R3D_UpdateMesh(&dynamic_, update, nullptr))
            TraceLog(LOG_ERROR, "R3D ornament upload failed");
        revision_ = changes->revision();
    }
    {
        LE_ZONE("R3D submission");
        frame.begin(camera, photo);
        const auto power = std::max({light.sunlight.x, light.sunlight.y, light.sunlight.z});
        if (power > .001f) {
            const auto v = light.sunlight / power;
            auto sun =
                R3D_CreateDirLight(Vector3Negate(light.sun_direction),
                                   rgb({std::sqrt(v.x), std::sqrt(v.y), std::sqrt(v.z)}), power * 3.1f);
            sun.range = 115;
            if (light.cast_shadows && light.sun_direction.y > .055f)
                R3D_PushLightEx(sun, shadow_, true);
            else
                R3D_PushLight(sun);
        }
        if (night > .01f)
            for (auto& lamp : lamps_) {
                const float distance = Vector3Distance(lamp.center, view.position);
                if (distance >= 65) continue;
                const auto energy = lamp.power * night * Clamp((65 - distance) * .1f, 0, 1);
                const auto pos = lamp.center + lamp.normal * .36f;
                auto bulb = R3D_CreateOmniLight(
                    pos, lamp.pole ? 11.f : 6.f,
                    lamp.pole ? Color{255, 226, 194, 255} : Color{255, 179, 110, 255}, energy);
                bulb.falloff = 2;
                R3D_PushLight(bulb);
            }
        if (R3D_IsProbeValid(probe_))
            R3D_PushProbe(probe_, relight ? R3D_PROBE_UPDATE_FULL : R3D_PROBE_UPDATE_NONE);
        for (auto& [mesh, layer] : parts_) {
            if ((layer == buildings && !detailed) || (layer == volumes && detailed)) continue;
            if ((layer == foliage || layer == woods) && !plants) continue;
            auto material = R3D_GetDefaultMaterial();
            material.alphaCutoff = 0;
            if (layer == buildings || layer == fixtures || layer == volumes)
                material.shader = facade_;
            else if (layer == foliage || layer == woods) {
                material.shader = leaf_;
                material.cullMode = R3D_CULL_NONE;
            } else if (layer == sea)
                material.shader = sea_;
            else {
                material.shader = ground_;
                material.uvOffset.y = 4096 * static_cast<float>(layer);
            }
            R3D_DrawMesh(mesh, material, {}, 1);
        }
        if (changes && changes->triangles() && dynamic_.vertexCount) {
            auto material = R3D_GetDefaultMaterial();
            material.alphaCutoff = 0;
            material.shader = facade_;
            R3D_DrawMesh(dynamic_, material, {}, 1);
        }
        if (display.life && display.life_renderer &&
            !actors_.draw(*display.life_renderer, *display.life, view, light, true))
            TraceLog(LOG_ERROR, "R3D actor submission failed");
    }
    LE_ZONE("R3D execute");
    LE_GPU_ZONE("R3D deferred, forward and output");
    R3D_End();
}
} // namespace coastal

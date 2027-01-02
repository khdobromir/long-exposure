#include "profiling.hpp"
#include "scene.hpp"
#include "region.hpp"
#include "vegetation.hpp"
#include "climate.hpp"
#include "weather_render.hpp"
#include "life.hpp"
#include "transformation_render.hpp"

#include <rlgl.h>
#include <raymath.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>
#include <filesystem>
#include <exception>
#include <random>

namespace {
// Four lights per four-metre cell, packed as pairs of RGBA32F texels.
constexpr int light_side = 112, light_slots = 4;
struct Emitter {
    Vector4 source; // world centre and power
    Vector4 shape;  // outward XZ, half width, colour temperature
};
using LightCell = std::array<Emitter, light_slots>;
static_assert(sizeof(LightCell) == light_slots * 8 * sizeof(float));

void index_lights(std::vector<LightCell>& cells, const std::vector<buildings::Batch>& batches) {
    using buildings::Finish;
    for (const auto& batch : batches) {
        const auto& mesh = batch.surface;
        for (std::size_t i = 0; i + 3 < batch.colors.size(); ++i) {
            const auto finish = static_cast<Finish>(batch.colors[i].a);
            const bool pane = finish == Finish::display || finish == Finish::shop_glass;
            const bool pole = finish == Finish::luminaire;
            if (!pole && !pane && finish != Finish::signboard && finish != Finish::diamond &&
                finish != Finish::sunrise) continue;
            // Each of these finishes is a quad. Use only the underside of a street lamp.
            const auto k = 3 * i;
            i += 3;
            if (pole && mesh.normals[k + 1] > -.9f) continue;
            const Vector2 out{mesh.normals[k], mesh.normals[k + 2]};
            const auto& p = mesh.positions;
            const Vector3 a{p[k], p[k+1], p[k+2]}, b{p[k+6], p[k+7], p[k+8]};
            const auto center = (a + b) * .5f;
            const float width = std::hypot(a.x - b.x, a.z - b.z);
            if (!pole && !pane && width < .5f) continue;
            const float power = pole ? 14.f : pane ? std::min(width, 3.f) * 2.2f : 1.6f;
            const float tint = pole ? 1.f : finish == Finish::display ? .48f : 0.f;
            const Emitter emitter{{center.x, center.y, center.z, power}, {out.x, out.y, width*.5f, tint}};
            const int cx = static_cast<int>(std::floor(center.x/4)) + light_side/2;
            const int cz = static_cast<int>(std::floor(center.z/4)) + light_side/2;
            for (int z = std::max(0, cz-3); z <= std::min(cz+3, light_side-1); ++z) {
                for (int x = std::max(0, cx-3); x <= std::min(cx+3, light_side-1); ++x) {
                    const Vector2 at{static_cast<float>(x-light_side/2)*4+2, static_cast<float>(z-light_side/2)*4+2};
                    const auto score = [&](const Emitter& e) {
                        const Vector2 d = at - Vector2{e.source.x, e.source.z};
                        const float front = d.x*e.shape.x + d.y*e.shape.y;
                        return front < -3.f ? 0.f : e.source.w / (4.f + Vector2LengthSqr(d));
                    };
                    auto& cell = cells[static_cast<std::size_t>(z*light_side+x)];
                    auto weakest = std::ranges::min_element(cell, {}, score);
                    if (score(emitter) > score(*weakest)) *weakest = emitter;
                }
            }
        }
    }
}

bool load_tile(Material& material, int slot, const char* sampler, const char* file, int side = 512) {
    LE_ZONE("Load surface tile");
    const auto path = (std::filesystem::path(GetApplicationDirectory()) / "assets" / "materials" / file).string();
    const int location = GetShaderLocation(material.shader, sampler);
    if (location < 0) {
        TraceLog(LOG_ERROR, "Missing material sampler %s", sampler);
        return false;
    }
    Image image = LoadImage(path.c_str());
    if (!IsImageValid(image) || image.width != side || image.height != side ||
        image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        TraceLog(LOG_ERROR, "Expected %dx%d RGBA8 surface tile at %s", side, side, path.c_str());
        UnloadImage(image);
        return false;
    }
    LE_ZONE("Upload surface tile");
    auto& tile = material.maps[slot].texture;
    tile = LoadTextureFromImage(image);
    UnloadImage(image);
    if (IsTextureValid(tile)) GenTextureMipmaps(&tile);
    if (!IsTextureValid(tile) || tile.mipmaps != std::bit_width(static_cast<unsigned>(side))) {
        TraceLog(LOG_ERROR, "Failed to upload surface tile and mipmaps for %s", file);
        return false;
    }
    SetTextureFilter(tile, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(tile, TEXTURE_WRAP_REPEAT);
    material.shader.locs[SHADER_LOC_MAP_DIFFUSE + slot] = location;
#ifdef LE_GL_MARKERS
    markers::texture(tile.id, file);
#endif
    return true;
}

Shader load_shader(const char* fragment_name, const char* vertex_name = "reference.vert") {
    const auto dir = std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders";
    const auto vertex = (dir / vertex_name).string();
    const auto fragment = (dir / fragment_name).string();
    // LoadShader can silently substitute a built-in stage for a missing file.
    if (FileExists(vertex.c_str()) && FileExists(fragment.c_str())) {
        return LoadShader(vertex.c_str(), fragment.c_str());
    }
    TraceLog(LOG_WARNING, "Missing shader files in %s", dir.string().c_str());
    return {};
}
} // namespace

ReferenceScene::ReferenceScene() : shader_(load_shader("reference.frag")) {}

ReferenceScene::~ReferenceScene() {
    UnloadShader(shader_);
}

bool ReferenceScene::valid() const {
    return IsShaderValid(shader_) && shader_.id != rlGetShaderIdDefault();
}

void ReferenceScene::draw(SceneState state) const {
    constexpr Camera3D camera{{5, 4, 8}, {0, 0.8f, 0}, {0, 1, 0}, 44, CAMERA_PERSPECTIVE};
    ClearBackground({30, 39, 54, 255});
    BeginMode3D(camera);
    DrawPlane({0, -0.01f, 0}, {16, 16}, {60, 74, 88, 255});
    DrawGrid(16, 1);

    constexpr Vector3 origin{-1, 0.02f, 2};
    DrawLine3D(origin, {0, 0.02f, 2}, RED);
    DrawLine3D(origin, {-1, 1.02f, 2}, GREEN);
    DrawLine3D(origin, {-1, 0.02f, 3}, BLUE);

    BeginShaderMode(shader_);
    rlPushMatrix();
    rlRotatef(state.angle, 0, 1, 0);
    DrawCube({0, 0.8f, 0}, 1.6f, 1.6f, 1.6f, {255, 131, 94, 255});
    rlPopMatrix();
    DrawSphere({-2.5f, 0.85f, 0}, 0.85f, {104, 221, 202, 255});
    DrawCylinder({2.5f, 0, 0}, 0.6f, 0.6f, 2, 32, {255, 208, 112, 255});
    EndShaderMode();
    EndMode3D();
}

CityScene::CityScene(const district::District& city) : material_(LoadMaterialDefault()) {
    material_.shader = load_shader("district.frag");
    if (!IsShaderValid(material_.shader) || material_.shader.id == rlGetShaderIdDefault()) return;
    eye_location_ = GetShaderLocation(material_.shader, "eye");

    // Positions and byte colors only. UploadMesh copies both arrays into the VAO.
    std::vector<float> positions;
    std::vector<unsigned char> colors;
    positions.reserve(city.faces.size() * 18);
    colors.reserve(city.faces.size() * 24);
    for (const auto& face : city.faces) {
        const auto [a, b, c, d, color] = face;
        const auto vertex = [&](Vector3 point) {
            positions.insert(positions.end(), {point.x, point.y, point.z});
            colors.insert(colors.end(), {color.r, color.g, color.b, color.a});
        };
        vertex(a);
        vertex(b);
        vertex(c);
        if (d != c) {
            vertex(a);
            vertex(c);
            vertex(d);
        }
    }
    mesh_.vertexCount = static_cast<int>(positions.size() / 3);
    mesh_.triangleCount = mesh_.vertexCount / 3;
    mesh_.vertices = positions.data();
    mesh_.colors = colors.data();
    UploadMesh(&mesh_, false);
    // UnloadMesh owns the GPU handles, not the temporary vectors.
    mesh_.vertices = nullptr;
    mesh_.colors = nullptr;
}

CityScene::~CityScene() {
    UnloadMesh(mesh_);
    UnloadMaterial(material_);
}

bool CityScene::valid() const {
    return mesh_.vaoId != 0 && mesh_.triangleCount > 0 && eye_location_ >= 0;
}

void CityScene::draw(const View& view) const {
    ClearBackground({204, 219, 230, 255});
    const Camera3D camera{
        view.position, view.position + view.direction(), {0, 1, 0}, view.fov, CAMERA_PERSPECTIVE};
    const double near_plane = rlGetCullDistanceNear(), far_plane = rlGetCullDistanceFar();
    rlSetClipPlanes(0.08, 620);
    BeginMode3D(camera);
    rlSetClipPlanes(near_plane, far_plane);
    SetShaderValue(material_.shader, eye_location_, &view.position, SHADER_UNIFORM_VEC3);
    DrawMesh(mesh_, material_, MatrixIdentity());
    EndMode3D();
}

TerrainScene::TerrainScene(Scene scene) : material_(LoadMaterialDefault()), scene_(scene) {
    material_.shader = load_shader("terrain.frag", "terrain.vert");
    if (!IsShaderValid(material_.shader) || material_.shader.id == rlGetShaderIdDefault()) return;
    eye_ = GetShaderLocation(material_.shader, "eye");
    mode_ = GetShaderLocation(material_.shader, "mode");
    contours_ = GetShaderLocation(material_.shader, "contours");
    road_mode_ = GetShaderLocation(material_.shader, "roadMode");
    parcel_mode_ = GetShaderLocation(material_.shader, "parcelMode");
    range_ = GetShaderLocation(material_.shader, "elevations");
    coastal_ = GetShaderLocation(material_.shader, "coastal");
    crossings_ = GetShaderLocation(material_.shader, "crossings");
    planted_ = GetShaderLocation(material_.shader, "planted");
    terrain_light_.bind(material_.shader);
    // Slots 0–5 carry district data and 7–9 are cubemaps in DrawMesh.
    if (scene_ != Scene::terrain &&
        (!load_tile(material_, MATERIAL_MAP_HEIGHT, "asphaltMap", "asphalt.png", 1024) ||
         !load_tile(material_, MATERIAL_MAP_BRDF, "concreteMap", "concrete.png"))) return;
    std::array<unsigned char, 256 * 256> grain{};
    std::minstd_rand random(817);
    for (auto& sample : grain) sample = static_cast<unsigned char>(random() >> 16);
    auto& detail = material_.maps[MATERIAL_MAP_NORMAL].texture;
    detail = LoadTextureFromImage({grain.data(), 256, 256, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE});
    if (!IsTextureValid(detail)) return;
    GenTextureMipmaps(&detail);
    if (detail.mipmaps <= 1) return;
    SetTextureFilter(detail, TEXTURE_FILTER_TRILINEAR);
    material_.shader.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(material_.shader, "grainMap");
    weather_texture_ = LoadTextureFromImage({weather_grid_.cells.data(), climate::WeatherGrid::side,
        climate::WeatherGrid::side, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    if (IsTextureValid(weather_texture_)) {
#ifdef LE_GL_MARKERS
        markers::texture(weather_texture_.id, "Regional weather");
#endif
        SetTextureFilter(weather_texture_, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(weather_texture_, TEXTURE_WRAP_CLAMP);
    } else TraceLog(LOG_WARNING, "Regional weather texture unavailable, using observer conditions");
    material_.maps[MATERIAL_MAP_ROUGHNESS].texture = weather_texture_;
    if (built_scene()) {
        auto leaves = vegetation::leaves();
        foliage_ = LoadMaterialDefault();
        foliage_.shader = load_shader("vegetation.frag", "terrain.vert");
        if (!IsShaderValid(foliage_.shader) || foliage_.shader.id == rlGetShaderIdDefault()) return;
        if (GetShaderLocation(foliage_.shader, "texture0") < 0 ||
            GetShaderLocation(material_.shader, "texture1") < 0)
            return;
        auto& mask = foliage_.maps[MATERIAL_MAP_DIFFUSE].texture;
        mask = LoadTextureFromImage({leaves.data(), vegetation::resolution, vegetation::resolution, 1,
                                     PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
        if (!IsTextureValid(mask)) return;
        GenTextureMipmaps(&mask);
        if (mask.mipmaps <= 1) return;
        SetTextureFilter(mask, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(mask, TEXTURE_WRAP_CLAMP);
        foliage_eye_ = GetShaderLocation(foliage_.shader, "eye");
        foliage_coast_ = GetShaderLocation(foliage_.shader, "coastal");
        foliage_light_.bind(foliage_.shader);
        architecture_ = LoadMaterialDefault();
        architecture_.shader = load_shader("architecture.frag", "terrain.vert");
        const auto shader = architecture_.shader;
        if (!IsShaderValid(shader) || shader.id == rlGetShaderIdDefault()) return;
        building_eye_ = GetShaderLocation(shader, "eye");
        building_coast_ = GetShaderLocation(shader, "coastal");
        building_light_.bind(shader);
        if (!load_tile(architecture_, MATERIAL_MAP_DIFFUSE, "ceramicMap", "ceramic.png") ||
            !load_tile(architecture_, MATERIAL_MAP_SPECULAR, "timberMap", "timber.png") ||
            !load_tile(architecture_, MATERIAL_MAP_HEIGHT, "paintMap", "paint.png")) return;
        const int concrete = GetShaderLocation(shader, "concreteMap");
        if (concrete < 0) {
            TraceLog(LOG_ERROR, "Missing material sampler concreteMap");
            return;
        }
        shader.locs[SHADER_LOC_MAP_BRDF] = concrete;
        architecture_.maps[MATERIAL_MAP_BRDF].texture = material_.maps[MATERIAL_MAP_BRDF].texture;
        architecture_.maps[MATERIAL_MAP_NORMAL].texture = detail;
        auto& lights = material_.maps[MATERIAL_MAP_OCCLUSION].texture;
        constexpr int width = light_side * light_slots * 2;
        constexpr int format = PIXELFORMAT_UNCOMPRESSED_R32G32B32A32;
        lights = {rlLoadTexture(nullptr, width, light_side, format, 1), width, light_side, 1, format};
        if (!IsTextureValid(lights)) return;
        architecture_.maps[MATERIAL_MAP_OCCLUSION].texture = lights;
        shader.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(shader, "grainMap");
        wire_ = LoadMaterialDefault();
        wire_.shader = load_shader("wire.frag", "wire.vert");
        if (!IsShaderValid(wire_.shader) || wire_.shader.id == rlGetShaderIdDefault()) return;
        wire_eye_ = GetShaderLocation(wire_.shader, "eye");
        wire_coast_ = GetShaderLocation(wire_.shader, "coastal");
        viewport_ = GetShaderLocation(wire_.shader, "viewport");
        wire_light_.bind(wire_.shader);
        for (auto* receiver : {&architecture_, &foliage_, &wire_})
            receiver->maps[MATERIAL_MAP_ROUGHNESS].texture = weather_texture_;
        // Optional cached real directional shadow pass. A missing/unsupported
        // target degrades to the same diffuse/ambient lighting, not a bad frame.
        shadow_material_ = LoadMaterialDefault();
        shadow_material_.shader = load_shader("shadow.frag", "shadow.vert");
        if (IsShaderValid(shadow_material_.shader) &&
            shadow_material_.shader.id != rlGetShaderIdDefault()) {
            shadow_cutout_ = GetShaderLocation(shadow_material_.shader, "cutout");
            shadow_target_ = LoadRenderTexture(shadow_resolution, shadow_resolution);
            if (IsRenderTextureValid(shadow_target_)) {
#ifdef LE_GL_MARKERS
                markers::texture(shadow_target_.texture.id, "Packed sun depth");
#endif
                SetTextureFilter(shadow_target_.texture, TEXTURE_FILTER_POINT);
                SetTextureWrap(shadow_target_.texture, TEXTURE_WRAP_CLAMP);
                for (auto* material : {&material_, &architecture_, &foliage_})
                    material->maps[MATERIAL_MAP_EMISSION].texture = shadow_target_.texture;
            }
        }
    }
    if (scene_ != Scene::coast) return;
    sea_ = LoadMaterialDefault();
    sea_.shader = load_shader("water.frag", "terrain.vert");
    sky_ = load_shader("sky.frag", "sky.vert");
    if (!IsShaderValid(sea_.shader) || sea_.shader.id == rlGetShaderIdDefault() || !IsShaderValid(sky_) ||
        sky_.id == rlGetShaderIdDefault())
        return;
    sea_eye_ = GetShaderLocation(sea_.shader, "eye");
    time_ = GetShaderLocation(sea_.shader, "seconds");
    sky_forward_ = GetShaderLocation(sky_, "forward");
    sky_right_ = GetShaderLocation(sky_, "right");
    sky_up_ = GetShaderLocation(sky_, "up");
    sky_eye_ = GetShaderLocation(sky_, "eye");
    sky_light_.bind(sky_);
    sea_light_.bind(sea_.shader);
    sea_.maps[MATERIAL_MAP_ROUGHNESS].texture = weather_texture_;
    if (IsRenderTextureValid(shadow_target_))
        sea_.maps[MATERIAL_MAP_EMISSION].texture = shadow_target_.texture;
}

TerrainScene::~TerrainScene() {
    // Detach borrowed textures before raylib destroys the receiver materials.
    for (auto* receiver : {&material_, &architecture_, &foliage_, &wire_, &sea_}) {
        if (!receiver->maps) continue;
        receiver->maps[MATERIAL_MAP_EMISSION].texture = {};
        receiver->maps[MATERIAL_MAP_ROUGHNESS].texture = {};
    }
    if (weather_texture_.id) UnloadTexture(weather_texture_);
    if (shadow_material_.maps) {
        shadow_material_.maps[MATERIAL_MAP_DIFFUSE].texture = {};
        UnloadMaterial(shadow_material_);
    }
    if (shadow_target_.id) UnloadRenderTexture(shadow_target_);
    if (foliage_.maps) UnloadMaterial(foliage_);
    if (wire_.maps) UnloadMaterial(wire_);
    if (architecture_.maps) {
        architecture_.maps[MATERIAL_MAP_BRDF].texture = {};
        architecture_.maps[MATERIAL_MAP_OCCLUSION].texture = {};
        architecture_.maps[MATERIAL_MAP_NORMAL].texture = {};
        UnloadMaterial(architecture_);
    }
    if (sea_.maps) UnloadMaterial(sea_);
    if (sky_.id) UnloadShader(sky_);
    UnloadMaterial(material_);
}

TerrainScene::Part::~Part() {
    mesh.indices = nullptr;
    UnloadMesh(mesh);
}

bool TerrainScene::Part::upload(terrain::Section& data, roads::RoadMesh* road, float* attributes,
                                buildings::Batch* architecture) {
    // raylib selects indexed drawing by testing mesh.indices even with a VAO.
    indices = std::move(data.indices);
    mesh.vertexCount = static_cast<int>(data.positions.size() / 3);
    if (!data.positions.empty()) {
        bounds.min = bounds.max = {data.positions[0], data.positions[1], data.positions[2]};
        for (std::size_t i = 0; i + 2 < data.positions.size(); i += 3) {
            const Vector3 p{data.positions[i], data.positions[i+1], data.positions[i+2]};
            bounds.min = Vector3Min(bounds.min, p);
            bounds.max = Vector3Max(bounds.max, p);
        }
    }
    mesh.triangleCount = static_cast<int>(indices.size() / 3);
    mesh.vertices = data.positions.data();
    mesh.normals = data.normals.data();
    mesh.indices = indices.data();
    mesh.tangents = attributes;
    if (architecture) {
        mesh.colors = reinterpret_cast<unsigned char*>(architecture->colors.data());
        mesh.texcoords = architecture->uv.data();
    }
    if (road) {
        mesh.colors = road->minor.data();
        mesh.tangents = road->bands.data();
        mesh.texcoords = road->paint.data();
        mesh.texcoords2 = road->grading.data();
    }
    UploadMesh(&mesh, false);
    mesh.vertices = nullptr;
    mesh.normals = nullptr;
    mesh.colors = nullptr;
    mesh.tangents = nullptr;
    mesh.texcoords = nullptr;
    mesh.texcoords2 = nullptr;
    return mesh.vaoId && mesh.vboId && mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION] &&
           mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL] &&
           mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES] &&
           (!architecture || (mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR] &&
                              mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD])) &&
           (!attributes || mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TANGENT]) &&
           (!road || (mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR] &&
                      mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TANGENT] &&
                      mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD] &&
                      mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD2]));
}

bool TerrainScene::upload_original(const terrain::Field& field, std::vector<Part>& parts) {
    auto data = terrain::build_sections(field);
    std::vector<Part> next(data.size());
    for (std::size_t i = 0; i < next.size(); ++i)
        if (!next[i].upload(data[i])) return false;
    parts.swap(next);
    return true;
}

bool TerrainScene::compare() {
    if (!original_) return false;
    try {
        if (comparison_.empty() && !upload_original(*original_, comparison_)) return false;
    } catch (const std::exception& e) {
        TraceLog(LOG_WARNING, "Comparison failed: %s", e.what());
        return false;
    }
    comparing_ = !comparing_;
    return true;
}

bool TerrainScene::toggle_primary() {
    if ((scene_ != Scene::streets && !parcel_scene()) || comparing_) return false;
    primary_only_ = !primary_only_;
    if (rebuild(seed_)) return true;
    primary_only_ = !primary_only_;
    return false;
}

bool TerrainScene::toggle_parcels() {
    if (!parcel_scene() || comparing_ || primary_only_) return false;
    streets_only_ = !streets_only_;
    if (rebuild(seed_)) return true;
    streets_only_ = !streets_only_;
    return false;
}

void TerrainScene::toggle_coast() {
    if (scene_ != Scene::coast || comparing_) return;
    district_only_ = !district_only_;
    field_->show_coast(!district_only_);
}

void TerrainScene::toggle_plants() {
    if (!field().architecture()) return;
    bare_ = !bare_;
    field_->show_plants(!bare_);
}

void TerrainScene::toggle_preview() {
    if (!field().development()) return;
    preview_ = !preview_;
    field_->show_buildings(!preview_ && !plots_only_);
}

void TerrainScene::toggle_buildings() {
    if (!built_scene() || !field().development()) return;
    plots_only_ = !plots_only_;
    preview_ = false;
    field_->show_buildings(!plots_only_);
}

Observer TerrainScene::spawn() const {
    if (field().coastal() && field().architecture())
        return Observer(field(), {{lookout_.x, 0, lookout_.y}, 18, -7, 42});
    if (!network_ || comparing_ || network_->anchors[roads::overlook].node == roads::missing)
        return Observer(field());
    const auto& graph = network_->graph;
    const auto& node = graph.nodes[network_->anchors[roads::overlook].node];
    const auto& line = graph.edges[node.incident.front()].line;
    const auto at = line.size() / 4;
    const auto p = line[at].xz;
    const auto delta = line[std::min(line.size() - 1, at + 14)].xz - p;
    return Observer(field(), {{p.x, 0, p.y}, std::atan2(delta.x, -delta.y) * RAD2DEG, -10});
}

bool TerrainScene::rebuild(terrain::Seed seed) try {
    LE_ZONE("District construction and replacement");
    if (!material_.maps || material_.maps[MATERIAL_MAP_NORMAL].texture.mipmaps <= 1) return false;
    if (eye_ < 0 || mode_ < 0 || contours_ < 0 || range_ < 0 || road_mode_ < 0 || parcel_mode_ < 0)
        return false;
    if (built_scene() &&
        (!material_.maps[MATERIAL_MAP_OCCLUSION].texture.id || building_eye_ < 0 || building_coast_ < 0 || wire_eye_ < 0 || wire_coast_ < 0 || viewport_ < 0 ||
         planted_ < 0 || foliage_eye_ < 0 || foliage_coast_ < 0))
        return false;
    if (scene_ == Scene::coast && (coastal_ < 0 || crossings_ < 0 || sea_eye_ < 0 || time_ < 0 ||
                                   sky_forward_ < 0 || sky_right_ < 0 || sky_up_ < 0))
        return false;
    const double start = GetTime();
    auto next = terrain::generate(seed);
    TerrainTimings timing;
    timing.generation = (GetTime() - start) * 1000;
    std::optional<terrain::Field> original;
    std::optional<roads::Network> network;
    std::optional<roads::Surface> surface;
    std::optional<streets::District> local;
    if (scene_ != Scene::terrain) {
        LE_ZONE("Street generation and integration");
        network = roads::generate(next);
        for (const auto& link : network->links)
            if (link.failure != roads::Failure::none)
                TraceLog(LOG_WARNING, "Seed %u: %s: %s", static_cast<unsigned>(seed), link.name,
                         roads::describe(link.failure));
        for (roads::Id i = 0; i < roads::places; ++i)
            if (network->anchors[i].node == roads::missing)
                TraceLog(LOG_WARNING, "Unresolved destination: %s", roads::names[i]);
        if ((scene_ == Scene::streets || parcel_scene()) && !primary_only_)
            local = streets::grow(next, network->graph, seed);
        const double before = GetTime();
        surface = local ? roads::integrate(next, local->graph, terrain::coast, {}, local->stairs)
                        : roads::integrate(next, network->graph);
        if (surface->invalid_grades) {
            TraceLog(LOG_WARNING, "Seed %u: surface grade validation failed", static_cast<unsigned>(seed));
            return false;
        }
        timing.integration = (GetTime() - before) * 1000;
    }
    const double before = GetTime();
    auto data = terrain::build_sections(surface ? surface->field : next);
    timing.construction = (GetTime() - before) * 1000;
    std::vector<roads::RoadMesh> road_data;
    terrain::Section stair_data;
    parcels::Meshes development;
    buildings::StreetMeshes utilities;
    std::vector<buildings::Batch> architecture, volumes, boundaries;
    if (surface) {
        LE_ZONE("Road and district geometry");
        const double built = GetTime();
        road_data = roads::extract_roads(*surface, data);
        if (local) stair_data = streets::build_stairs(local->stairs);
        if (parcel_scene() && local && !streets_only_) {
            auto plan = parcels::develop(surface->field, *local, seed);
            if (plan.sites.empty() || network->unresolved()) return false;
            development = parcels::build_meshes(plan, data, road_data);
            surface->field.develop(std::move(plan));
            if (built_scene()) {
                auto& field = surface->field;
                field.build(*local, seed);
                buildings::shade_pads(development.mask, *field.development(), *field.architecture());
                boundaries = buildings::build_boundaries(*field.architecture());
                utilities = buildings::build_utilities(*field.architecture(), *field.development());
                const auto& lots = field.architecture()->lots;
                for (roads::Id i = 0; i < lots.size(); i++) {
                    const auto& site = field.development()->sites[i];
                    buildings::append(architecture, site, lots[i]);
                    buildings::append(volumes, site, lots[i], false);
                }
            }
        }
        original = std::move(next);
        next = std::move(surface->field);
        surface.reset();
        timing.road_mesh = (GetTime() - built) * 1000;
    }
    coast::Region region;
    if (scene_ == Scene::coast) {
        const double begin = GetTime();
        region = coast::generate(next, seed);
        next.show_coast(!district_only_);
        timing.regional = (GetTime() - begin) * 1000;
    }
    std::vector<buildings::Batch> local_plants, forest;
    std::vector<unsigned char> shade;
    if (auto* planting = next.plants()) {
        LE_ZONE("Vegetation geometry");
        local_plants = vegetation::mesh(planting->plants);
        shade = vegetation::shade(planting->plants, next.grid());
        forest = vegetation::woodland(region.land, seed);
    }
    std::vector<LightCell> lights;
    if (built_scene()) {
        lights.resize(light_side * light_side);
        index_lights(lights, architecture);
        index_lights(lights, utilities.hardware);
    }
    next.show_plants(!bare_);
    next.show_buildings(!preview_ && !plots_only_);
    std::vector<Part> landscape(region.land.empty() ? 0 : region.land.size() + 1),
        water(region.land.empty() ? 0 : 1);
    std::vector<Part> parts(data.size()), streets(road_data.size()),
        steps(stair_data.indices.empty() ? 0 : 1), comparison, sites(development.terraces.size()),
        hardware(utilities.hardware.size()), wires(utilities.wires.size()), fences(boundaries.size()),
        proxies(development.proxies.size()), buildings(architecture.size()), massing(volumes.size());
    int triangles = 0, road_triangles = 0;
    LE_ZONE("District upload and swap");
    const double upload = GetTime();
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].upload(data[i])) return false;
        triangles += parts[i].mesh.triangleCount;
    }
    for (std::size_t i = 0; i < streets.size(); ++i) {
        if (!streets[i].upload(road_data[i].surface, &road_data[i])) return false;
        road_triangles += streets[i].mesh.triangleCount;
    }
    if (!steps.empty()) {
        if (!steps.front().upload(stair_data)) return false;
        road_triangles += steps.front().mesh.triangleCount;
    }
    int proxy_triangles = 0, building_triangles = 0, massing_triangles = 0;
    const auto upload_batches = [](auto& batches, auto& targets, int& count) {
        for (std::size_t i = 0; i < targets.size(); ++i) {
            if (!targets[i].upload(batches[i].surface, nullptr, batches[i].material.data())) return false;
            count += targets[i].mesh.triangleCount;
        }
        return true;
    };
    const auto upload_buildings = [](auto& batches, auto& targets, int& count) {
        for (std::size_t i = 0; i < targets.size(); ++i) {
            if (!targets[i].upload(batches[i].surface, nullptr, nullptr, &batches[i])) return false;
            count += targets[i].mesh.triangleCount;
        }
        return true;
    };
    int boundary_triangles = 0;
    if (!upload_buildings(boundaries, fences, boundary_triangles) ||
        !upload_buildings(utilities.hardware, hardware, boundary_triangles) ||
        !upload_buildings(utilities.wires, wires, boundary_triangles) ||
        !upload_batches(development.terraces, sites, triangles) ||
        !upload_batches(development.proxies, proxies, proxy_triangles) ||
        !upload_buildings(architecture, buildings, building_triangles) ||
        !upload_buildings(volumes, massing, massing_triangles))
        return false;
    int regional = 0;
    if (!landscape.empty()) {
        for (std::size_t i = 0; i < region.land.size(); i++)
            if (!landscape[i].upload(region.land[i])) return false;
        if (!landscape.back().upload(region.port.surface, nullptr, region.port.material.data()) ||
            !water.front().upload(region.water))
            return false;
        for (const auto& part : landscape) regional += part.mesh.triangleCount;
    }
    std::vector<Part> plants(local_plants.size()), woodland(forest.size());
    int plant_triangles = 0, woodland_triangles = 0;
    if (!upload_buildings(local_plants, plants, plant_triangles) ||
        !upload_buildings(forest, woodland, woodland_triangles)) return false;
    const int components = network ? (local ? local->graph : network->graph).components() : 0;
    if (comparing_ && !upload_original(*original, comparison)) return false;
    if (parcel_scene()) {
        Texture2D mask{rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        if (!development.mask.empty()) {
            mask = LoadTextureFromImage({development.mask.data(), next.grid().nx, next.grid().nz, 1,
                                         PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
            if (!IsTextureValid(mask)) return false;
            SetTextureFilter(mask, TEXTURE_FILTER_BILINEAR);
        }
        Texture2D contact{};
        if (!shade.empty()) {
            contact = LoadTextureFromImage({shade.data(), next.grid().nx, next.grid().nz, 1,
                                            PIXELFORMAT_UNCOMPRESSED_GRAYSCALE});
            if (!IsTextureValid(contact)) {
                UnloadTexture(mask);
                return false;
            }
            SetTextureFilter(contact, TEXTURE_FILTER_BILINEAR);
            SetTextureWrap(contact, TEXTURE_WRAP_CLAMP);
        }
        auto& previous = material_.maps[MATERIAL_MAP_SPECULAR].texture;
        if (previous.id) UnloadTexture(previous);
        previous = contact;
        auto& current = material_.maps[MATERIAL_MAP_DIFFUSE].texture;
        if (current.id != rlGetTextureIdDefault()) UnloadTexture(current);
        current = mask;
    }
    if (!lights.empty()) UpdateTexture(material_.maps[MATERIAL_MAP_OCCLUSION].texture, lights.data());
    timing.upload = (GetTime() - upload) * 1000;
    // Commit only a complete replacement. Local parts release the previous VAOs.
    plants_.swap(plants);
    woodland_.swap(woodland);
    plant_triangles_ = plant_triangles;
    woodland_triangles_ = woodland_triangles;
    landscape_.swap(landscape);
    water_.swap(water);
    approaches_ = region.approaches;
    lookout_ = region.lookout;
    landscape_triangles_ = regional;
    meshes_.swap(parts);
    streets_.swap(streets);
    steps_.swap(steps);
    sites_.swap(sites);
    proxies_.swap(proxies);
    buildings_.swap(buildings);
    massing_.swap(massing);
    boundaries_.swap(fences);
    hardware_.swap(hardware);
    wires_.swap(wires);
    massing_triangles_ = massing_triangles + boundary_triangles;
    building_triangles_ = building_triangles + boundary_triangles;
    proxy_triangles_ = proxy_triangles;
    local_ = std::move(local);
    comparison_.swap(comparison);
    field_ = std::move(next);
    original_ = std::move(original);
    network_ = std::move(network);
    components_ = components;
    shadow_ready_ = false;
    seed_ = seed;
    triangles_ = triangles + road_triangles;
    road_triangles_ = road_triangles;
    timing.total = (GetTime() - start) * 1000;
    timings_ = timing;
    return true;
} catch (const std::exception& e) {
    TraceLog(LOG_WARNING, "Scene generation failed: %s", e.what());
    return false;
}

namespace {
void draw_sites(const parcels::Plan& plan, const terrain::Field& field, ParcelMode mode) {
    if (mode == ParcelMode::rejected) {
        for (auto r : plan.rejected) {
            auto p = r.position;
            constexpr Color colors[]{ORANGE, RED, VIOLET, MAROON, LIME, YELLOW};
            DrawSphereEx({p.x, field.ground(p.x, p.y) + .3f, p.y}, .83f, 4, 6,
                         colors[static_cast<int>(r.reason)]);
        }
        return;
    }
    if (mode != ParcelMode::access && mode != ParcelMode::sites) return;
    for (const auto& s : plan.sites) {
        const auto up = [&](Vector2 p) { return Vector3{p.x, s.level + .065f, p.y}; };
        if (mode == ParcelMode::sites) {
            auto q = s.shape();
            if (s.garden) {
                const auto& g = *s.garden;
                const auto mark = [&](Vector2 p) { return Vector3{p.x, field.ground(p.x, p.y) + .08f, p.y}; };
                for (roads::Id i = 1; i < 4; i++)
                    DrawLine3D(mark(g[i]), mark(g[(i + 1) % 4]), WHITE);
                DrawLine3D(mark(q[2]), mark(g[1]), WHITE);
                DrawLine3D(mark(q[3]), mark(g[0]), WHITE);
            }
            for (roads::Id i = 0; i < 4; i++)
                if (i != 2 || !s.garden) DrawLine3D(up(q[i]), up(q[(i + 1) % 4]), WHITE);
        } else {
            auto f = s.footprint;
            DrawTriangle3D(up(f[0]), up(f[2]), up(f[1]), {43, 52, 80, 255});
            DrawTriangle3D(up(f[0]), up(f[3]), up(f[2]), {43, 52, 80, 255});
            const Color tint = s.vehicle ? SKYBLUE : GOLD;
            DrawCylinderEx(up(s.at(-s.width / 2, .45f)), up(s.at(s.width / 2, .45f)), .11f, .11f, 5, tint);
            const auto v = [&](float d) {
                auto p = s.at(s.gate.x, d);
                return Vector3{p.x, field.ground(p.x, p.y) + .17f, p.y};
            };
            auto last = v(-s.clearance);
            for (float z = -s.clearance; z < s.gate.run + .9f; z += .4f) {
                auto next = v(z + .4f);
                DrawCylinderEx(last, next, .2f, .2f, 5, tint);
                last = next;
            }
            DrawSphereEx(last, .45f, 4, 6, WHITE);
        }
    }
}

void draw_paths(const roads::Network& network, const terrain::Field& field, const View& view, RoadMode mode) {
    if (mode != RoadMode::raw && mode != RoadMode::refined) return;
    const auto eye = view.position;
    const float altitude = eye.y - field.sample(eye.x, eye.z).height;
    const float size = std::clamp(altitude * 0.003f, 0.07f, 0.65f);
    const auto point = [&](Vector2 p) { return Vector3{p.x, field.sample(p.x, p.y).height + 0.12f, p.y}; };
    const auto stroke = [&](Vector2 a, Vector2 b, Color color) {
        DrawCylinderEx(point(a), point(b), size, size, 5, color);
    };
    if (mode == RoadMode::raw) {
        for (const auto& route : network.links) {
            for (roads::Id k = 0; k < route.raw.size(); ++k) {
                const auto p = route.raw[k];
                DrawSphereEx(point(p), size * 2.3f, 4, 6, {255, 235, 169, 255});
                if (!k) continue;
                // Drape long primitives so the ground cannot hide a chord.
                const auto a = route.raw[k - 1];
                const int steps = static_cast<int>(std::ceil(Vector2Distance(a, p) / 2));
                auto previous = a;
                for (int i = 1; i <= steps; ++i) {
                    const auto q = Vector2Lerp(a, p, static_cast<float>(i) / static_cast<float>(steps));
                    stroke(previous, q, {255, 135, 69, 255});
                    previous = q;
                }
            }
        }
    } else if (mode == RoadMode::refined) {
        for (const auto& e : network.graph.edges)
            for (roads::Id i = 1; i < e.line.size(); ++i)
                stroke(e.line[i - 1].xz, e.line[i].xz, {107, 248, 219, 255});
    }
}

// Screen-size markers stay readable even from the far side of the district.
void draw_nodes(const roads::Network& network, const roads::Graph& graph, Camera3D camera, RoadMode mode) {
    constexpr Color dark{25, 36, 49, 255}, amber{255, 201, 97, 255};
    const auto marker = [&](roads::Point site, std::size_t degree, const char* name) {
        const Vector3 p{site.xz.x, site.height + 0.3f, site.xz.y};
        if (Vector3DotProduct(p - camera.position, camera.target - camera.position) < 0.2f) return;
        const auto screen = GetWorldToScreen(p, camera);
        if (screen.x < 0 || screen.y < 0 || screen.x > static_cast<float>(GetScreenWidth()) ||
            screen.y > static_cast<float>(GetScreenHeight()))
            return;
        const int x = static_cast<int>(screen.x), y = static_cast<int>(screen.y);
        if (name) {
            const int w = MeasureText(name, 18);
            const int left = std::clamp(x - w / 2 - 9, 0, std::max(0, GetScreenWidth() - w - 18));
            const int top = y > 52 ? y - 47 : y + 16;
            DrawRectangle(left, top, w + 18, 28, Fade(dark, 0.94f));
            DrawText(name, left + 9, top + 5, 18, amber);
            DrawPoly(screen, 4, 11, 0, dark);
            DrawPoly(screen, 4, 7, 0, amber);
        } else if (degree == 1) {
            DrawRectangle(x - 8, y - 8, 16, 16, dark);
            DrawRectangle(x - 5, y - 5, 10, 10, WHITE);
        } else {
            const int size = degree > 2 ? 10 : 7;
            DrawCircle(x, y, static_cast<float>(size), dark);
            DrawCircle(x, y, static_cast<float>(size - 3), degree > 2 ? WHITE : amber);
            if (degree > 2) DrawCircle(x, y, 3, dark);
        }
    };
    if (mode == RoadMode::graph)
        for (const auto& node : graph.nodes)
            marker(node.site, node.incident.size(), nullptr);
    if (mode == RoadMode::anchors)
        for (roads::Id i = 0; i < roads::places; ++i) {
            const auto id = network.anchors[i].node;
            if (id != roads::missing) marker(network.graph.nodes[id].site, 0, roads::names[i]);
        }
}

void draw_local(const streets::District& district, const terrain::Field& field, RoadMode mode) {
    if (mode == RoadMode::orientation || mode == RoadMode::suitability) {
        const auto point = [&](Vector2 p) { return Vector3{p.x, field.ground(p.x, p.y) + 0.4f, p.y}; };
        for (auto c : district.field) {
            const auto v = c.guide.axis * 3.5f;
            if (mode == RoadMode::orientation) {
                const Color color =
                    c.guide.hillside > 0.5f ? Color{254, 204, 86, 255} : Color{97, 244, 249, 255};
                DrawCylinderEx(point(c.center - v), point(c.center + v), 0.32f, 0.32f, 4, color);
            } else if (c.depth > 0) {
                const bool deep = c.depth >= 8 && c.depth < 30;
                const Color color = deep && c.guide.suitability > 0.35f ? Color{64, 236, 148, 255}
                                    : deep                              ? Color{255, 176, 77, 255}
                                                                        : Color{99, 112, 134, 255};
                DrawSphereEx(point(c.center), deep ? 2.45f : 1.55f, 4, 6, color);
            }
        }
    }
    if (mode == RoadMode::savings || mode == RoadMode::pedestrian) {
        for (auto shortcut : district.shortcuts) {
            const auto& edge = district.graph.edges[shortcut.edge];
            const auto color =
                mode == RoadMode::savings
                    ? (shortcut.saved >= 150 ? Color{255, 194, 61, 255} : Color{102, 232, 181, 255})
                    : (edge.kind == roads::Class::stair ? Color{202, 153, 255, 255}
                                                        : Color{103, 244, 180, 255});
            for (roads::Id i = 1; i < edge.line.size(); ++i) {
                auto xyz = [](roads::Point p) { return Vector3{p.xz.x, p.height + 0.38f, p.xz.y}; };
                DrawCylinderEx(xyz(edge.line[i - 1]), xyz(edge.line[i]), 1.2f, 1.2f, 5, color);
            }
        }
    }
    if (mode == RoadMode::landings) {
        for (const auto& stairs : district.stairs)
            for (int f = 0; f <= stairs.flights; ++f) {
                const float s = f == 0                ? -0.75f
                                : f == stairs.flights ? stairs.run() + 0.75f
                                                      : stairs.begin(f) - stairs.landing / 2;
                const auto p = stairs.at(s);
                DrawSphereEx({p.x, stairs.height(s) + 0.3f, p.y}, 0.95f, 4, 6, GOLD);
            }
    }
}

void draw_features(const terrain::Field& field) {
    const auto grid = field.grid();
    const auto point = [&](float x, float z) { return Vector3{x, field.sample(x, z).height + 0.20f, z}; };
    constexpr Color ridge{255, 175, 69, 255}, valley{74, 229, 255, 255}, level{255, 240, 174, 255};
    for (auto c : terrain::coast.curves) {
        const auto color = c.rise > 0 ? ridge : valley;
        const float start = std::max(-grid.half_z(), c.start), end = std::min(grid.half_z(), c.end);
        auto last = point(c.center(start), start);
        for (float z = start + 1; z <= end; z += 1) {
            auto next = point(c.center(z), z);
            if (grid.contains(next.x, z) && grid.contains(last.x, last.z))
                DrawCylinderEx(last, next, 0.54f, 0.54f, 5, color);
            last = next;
        }
        for (float z : {start, c.peak, end})
            if (grid.contains(c.center(z), z)) DrawSphereEx(point(c.center(z), z), 2.2f, 6, 10, color);
    }
    const float foot = terrain::coast.foot;
    DrawCylinderEx(point(-grid.half_x(), foot), point(grid.half_x(), foot), 0.6f, 0.6f, 6, level);
    for (auto t : terrain::coast.terraces) {
        auto center = point(t.center.x, t.center.y);
        DrawSphereEx(center, 1, 6, 10, level);
        DrawCircle3D(center, t.radius, {1, 0, 0}, 90, level);
    }
}
} // namespace

void TerrainScene::update_shadows(const View& view, const Lighting& light,
                                  const transformation::Renderer* transformations, bool first_sample) const {
    if (!light.cast_shadows || !IsRenderTextureValid(shadow_target_) || shadow_cutout_ < 0 ||
        light.sun_direction.y < .055f || Vector3Length(light.sunlight) < .045f)
        return;
    const Vector3 direction = Vector3Normalize(light.sun_direction);
    // Snap the footprint to a coarse world lattice. Reuse it across ordinary
    // motion and sub-degree solar changes; geometry is otherwise static.
    const Vector2 center{std::round(view.position.x / 34.f) * 34.f,
                         std::round(view.position.z / 34.f) * 34.f};
    const unsigned layers = (field().architecture() ? 1u : 0u) |
                            (field().plants() ? 2u : 0u) | (field().coastal() ? 4u : 0u) |
                            (detailed_ ? 8u : 0u) | (preview() ? 16u : 0u) |
                            (comparing_ ? 32u : 0u);
    const auto* transforms = field().architecture() && detailed_ && !preview() && !comparing_
        ? transformations : nullptr;
    const auto transform_revision = transforms ? transforms->revision() : 0;
    // A third of a texel bounds the projected displacement even at full
    // speed. Measure from the last rendered pose, independent of weather.
    constexpr float tolerance = 255.f / (3.f * shadow_resolution);
    const bool transform_change = transforms != cached_transforms_ ||
        (transforms && transform_revision != cached_transform_revision_ &&
         (first_sample || transforms->displaced(cached_pose_, tolerance)));
    // Keep moving sunlight within about a quarter degree between updates.
    if (shadow_ready_ && cached_layers_ == layers && !transform_change &&
        Vector2DistanceSqr(center, cached_center_) < 1.f &&
        Vector3DotProduct(direction, cached_sun_) > (first_sample ? .9999999f : .99999f)) return;
    const Vector3 target{center.x, 23.f, center.y};
    const Vector3 up = direction.y > .97f ? Vector3{0,0,1} : Vector3{0,1,0};
    const Camera3D sun_camera{target + direction * 310.f, target, up, 255.f, CAMERA_ORTHOGRAPHIC};
    LE_ZONE("Shadow submission");
    LE_GPU_ZONE("Directional shadows");
    BeginTextureMode(shadow_target_);
    // Packed depth white is farther than any actual caster.
    ClearBackground(WHITE);
    const auto near_plane = rlGetCullDistanceNear(), far_plane = rlGetCullDistanceFar();
    rlSetClipPlanes(.20, 630.);
    BeginMode3D(sun_camera);
    rlSetClipPlanes(near_plane, far_plane);
    shadow_transform_ = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(direction, up));
    const Vector3 vertical = Vector3CrossProduct(right, direction);
    const auto draw = [&](const std::vector<Part>& parts) {
        for (const auto& part : parts) {
            // Light-space AABB support function excludes irrelevant regional batches.
            const Vector3 mid = (part.bounds.min + part.bounds.max) * .5f - target;
            const Vector3 ext = (part.bounds.max - part.bounds.min) * .5f;
            const auto touches = [&](Vector3 axis) {
                const float radius = std::abs(axis.x)*ext.x+std::abs(axis.y)*ext.y+std::abs(axis.z)*ext.z;
                return std::abs(Vector3DotProduct(mid,axis)) <= 128.f + radius;
            };
            if (touches(right) && touches(vertical)) DrawMesh(part.mesh, shadow_material_, MatrixIdentity());
        }
    };
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    const int solid = 0, leaf = 1;
    SetShaderValue(shadow_material_.shader, shadow_cutout_, &solid, SHADER_UNIFORM_INT);
    draw(meshes_);
    draw(streets_); draw(steps_); draw(sites_);
    if (field().architecture()) {
        draw(detailed_ ? buildings_ : massing_);
        if (transforms) transforms->draw(shadow_material_);
        draw(boundaries_); draw(hardware_);
    } else if (preview()) draw(proxies_);
    if (field().coastal()) draw(landscape_);
    if (field().plants()) {
        shadow_material_.maps[MATERIAL_MAP_DIFFUSE].texture = foliage_.maps[MATERIAL_MAP_DIFFUSE].texture;
        SetShaderValue(shadow_material_.shader, shadow_cutout_, &leaf, SHADER_UNIFORM_INT);
        draw(plants_);
        // The dense island forest already has its own canopy shading; distant
        // woodland geometry is intentionally not an extra caster.
        shadow_material_.maps[MATERIAL_MAP_DIFFUSE].texture = {
            rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    }
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
    cached_layers_ = layers;
    cached_center_ = center;
    cached_sun_ = direction;
    cached_transforms_ = transforms;
    cached_transform_revision_ = transform_revision;
    if (transforms) transforms->remember(cached_pose_);
    shadow_ready_ = true;
}

void TerrainScene::prepare_photo(const View& view, const Lighting& lighting,
                                const transformation::Renderer* transformations, bool first_sample) const {
    if (lighting.cast_shadows && built_scene() && !comparing_ && rlGetActiveFramebuffer() == 0)
        update_shadows(view, lighting, transformations, first_sample);
}

void TerrainScene::draw(const View& view, TerrainDisplay display, const Lighting& lighting) const {
    LE_ZONE("Scene submission");
    const bool photographic = display.mode == TerrainMode::shaded && display.road == RoadMode::final &&
        display.parcel == ParcelMode::off && !display.features && !display.contours && !comparing_;
    const bool want_shadows = lighting.cast_shadows && photographic && built_scene() && lighting.sun_direction.y >= .055f &&
        Vector3Length(lighting.sunlight) >= .045f;
    // A render-target owner (photo export) must prepare the cache before its FBO.
    // Beginning a nested raylib texture mode would discard that FBO.
    if (want_shadows && rlGetActiveFramebuffer() == 0)
        update_shadows(view, lighting, display.transformations, false);
    const bool cast = want_shadows && shadow_ready_;
    const bool regional = photographic && display.weather && weather_texture_.id;
    if (regional) {
        LE_ZONE("Weather grid");
        if (weather_grid_.update(*display.weather))
            UpdateTexture(weather_texture_, weather_grid_.cells.data());
    }
    LightingMaps maps{regional ? weather_texture_ : Texture2D{},
                            cast ? shadow_target_.texture : Texture2D{}, shadow_transform_};
    if (photographic && field().architecture() && !preview()) {
        maps.shopfronts = detailed_;
        maps.grid = material_.maps[MATERIAL_MAP_OCCLUSION].texture;
        maps.grain = material_.maps[MATERIAL_MAP_NORMAL].texture;
        if (display.life && display.life_renderer) {
            const auto actors = display.life->actors();
            for (std::size_t i=0; i<actors.size(); ++i) {
                if (actors[i].kind != life::Kind::tram || !actors[i].visible) continue;
                const auto pose = lighting.photo ? display.life->sample_at(i, lighting.photo->time(display.life->seconds(), .5))
                                                 : actors[i];
                maps.trams[maps.tram_count++] = life::tram_lights(pose);
                if (maps.tram_count == maps.trams.size()) break;
            }
        }
    }
    const Lighting neutral{};
    const Lighting& visual = photographic ? lighting : neutral;
    const auto illuminate = [&](const Illumination& binding) {
        binding.apply(visual, maps);
    };
    illuminate(terrain_light_);
    if (built_scene()) { illuminate(building_light_); illuminate(foliage_light_); illuminate(wire_light_); }
    if (field().coastal()) { illuminate(sky_light_); illuminate(sea_light_); }
    LE_GPU_ZONE("World");
    ClearBackground({210, 222, 228, 255});
    const bool target = rlGetActiveFramebuffer() != 0;
    const int canvas_width = target ? GetRenderWidth() : GetScreenWidth();
    const int canvas_height = target ? GetRenderHeight() : GetScreenHeight();
    const int coast = field().coastal();
    if (coast) {
        LE_GPU_ZONE("Sky");
        const auto forward = view.direction();
        const float h = std::tan(view.fov * DEG2RAD * .5f);
        const auto lateral = Vector3Normalize(Vector3CrossProduct(forward, {0, 1, 0}));
        const auto right = lateral * (h * static_cast<float>(GetRenderWidth()) /
                                      static_cast<float>(std::max(1, GetRenderHeight())));
        const auto up = Vector3CrossProduct(lateral, forward) * h;
        SetShaderValue(sky_, sky_forward_, &forward, SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_, sky_right_, &right, SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_, sky_up_, &up, SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_, sky_eye_, &view.position, SHADER_UNIFORM_VEC3);
        BeginShaderMode(sky_);
        if (regional) SetShaderValueTexture(sky_, sky_.locs[SHADER_LOC_MAP_ROUGHNESS], weather_texture_);
        DrawRectangle(0, 0, canvas_width, canvas_height, WHITE);
        EndShaderMode();
    } else {
        const auto color = [&](Vector3 p) {
            if (visual.photo) p = {std::pow(p.x,2.2f),std::pow(p.y,2.2f),std::pow(p.z,2.2f)};
            const auto channel = [](float x) { return static_cast<unsigned char>(std::clamp(x,0.f,1.f)*255.f); };
            return Color{channel(p.x),channel(p.y),channel(p.z),255};
        };
        DrawRectangleGradientV(0, 0, canvas_width, canvas_height,
                               color(visual.sky_zenith),color(visual.sky_horizon));
    }
    const Camera3D camera{
        view.position, view.position + view.direction(), {0, 1, 0}, view.fov, CAMERA_PERSPECTIVE};
    const double near_plane = rlGetCullDistanceNear(), far_plane = rlGetCullDistanceFar();
    // Keep one depth buffer across the shore. Increase the near distance
    // above the entire district, where the camera cannot approach a roof.
    if (coast)
        rlSetClipPlanes(std::clamp((view.position.y - 80.) * .04, .18, 4.), 11000);
    else
        rlSetClipPlanes(0.08, 620);
    BeginMode3D(camera);
    rlSetClipPlanes(near_plane, far_plane);
    const bool earthwork = !comparing_ && network_ && display.road == RoadMode::earthwork;
    const int mode = earthwork ? 4 : static_cast<int>(display.mode), contours = display.contours;
    const Vector2 range{field().minimum(), field().maximum()};
    SetShaderValue(material_.shader, eye_, &view.position, SHADER_UNIFORM_VEC3);
    const int planted = field().plants() != nullptr;
    SetShaderValue(material_.shader, planted_, &planted, SHADER_UNIFORM_INT);
    SetShaderValue(material_.shader, coastal_, &coast, SHADER_UNIFORM_INT);
    if (coast) SetShaderValue(material_.shader, crossings_, &approaches_, SHADER_UNIFORM_VEC2);
    SetShaderValue(material_.shader, mode_, &mode, SHADER_UNIFORM_INT);
    SetShaderValue(material_.shader, contours_, &contours, SHADER_UNIFORM_INT);
    SetShaderValue(material_.shader, range_, &range, SHADER_UNIFORM_VEC2);
    const int detail = field().development() ? static_cast<int>(display.parcel) : -1;
    SetShaderValue(material_.shader, parcel_mode_, &detail, SHADER_UNIFORM_INT);
    const bool tinted = display.road == RoadMode::graph || display.road == RoadMode::classes;
    const int terrain_only = !comparing_ && network_ && tinted ? -2 : -1;
    SetShaderValue(material_.shader, road_mode_, &terrain_only, SHADER_UNIFORM_INT);
    {
        LE_GPU_ZONE("Terrain");
        for (const auto& part : comparing_ ? comparison_ : meshes_)
            DrawMesh(part.mesh, material_, MatrixIdentity());
    }
    if (network_ && !comparing_) {
        const int road = static_cast<int>(display.road);
        SetShaderValue(material_.shader, road_mode_, &road, SHADER_UNIFORM_INT);
        {
            LE_GPU_ZONE("Streets");
            for (const auto& part : streets_)
                DrawMesh(part.mesh, material_, MatrixIdentity());
        }
        if (!steps_.empty() && !earthwork) {
            const int stairs = 20 + road;
            SetShaderValue(material_.shader, road_mode_, &stairs, SHADER_UNIFORM_INT);
            DrawMesh(steps_.front().mesh, material_, MatrixIdentity());
        }
        if (auto plan = field().development()) {
            const int layer = field().architecture() ? 42 : 40;
            SetShaderValue(material_.shader, road_mode_, &layer, SHADER_UNIFORM_INT);
            for (auto& part : sites_) DrawMesh(part.mesh, material_, MatrixIdentity());
            if (preview())
                for (auto& part : proxies_) DrawMesh(part.mesh, material_, MatrixIdentity());
            if (field().architecture()) {
                LE_GPU_ZONE("Architecture");
                SetShaderValue(architecture_.shader, building_eye_, &view.position, SHADER_UNIFORM_VEC3);
                SetShaderValue(architecture_.shader, building_coast_, &coast, SHADER_UNIFORM_INT);
                for (auto& part : boundaries_) DrawMesh(part.mesh, architecture_, MatrixIdentity());
                for (auto& part : hardware_) DrawMesh(part.mesh, architecture_, MatrixIdentity());
                for (auto& part : detailed_ ? buildings_ : massing_)
                    DrawMesh(part.mesh, architecture_, MatrixIdentity());
                if (photographic && detailed_ && !preview() && display.transformations)
                    display.transformations->draw(architecture_);
            }
            draw_sites(*plan, field(), display.parcel);
        }
        if (local_) draw_local(*local_, field(), display.road);
    }
    if (coast) {
        LE_GPU_ZONE("Shore and water");
        int layer = -3;
        SetShaderValue(material_.shader, road_mode_, &layer, SHADER_UNIFORM_INT);
        for (std::size_t i = 0; i + 1 < landscape_.size(); i++)
            DrawMesh(landscape_[i].mesh, material_, MatrixIdentity());
        layer = 43;
        SetShaderValue(material_.shader, road_mode_, &layer, SHADER_UNIFORM_INT);
        DrawMesh(landscape_.back().mesh, material_, MatrixIdentity());
        SetShaderValue(sea_.shader, sea_eye_, &view.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(sea_.shader, time_, &display.water_seconds, SHADER_UNIFORM_FLOAT);
        DrawMesh(water_.front().mesh, sea_, MatrixIdentity());
    }
    if (planted) {
        LE_GPU_ZONE("Vegetation");
        SetShaderValue(foliage_.shader, foliage_eye_, &view.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(foliage_.shader, foliage_coast_, &coast, SHADER_UNIFORM_INT);
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        for (auto& part : plants_) DrawMesh(part.mesh, foliage_, MatrixIdentity());
        if (coast)
            for (auto& part : woodland_) DrawMesh(part.mesh, foliage_, MatrixIdentity());
        rlEnableBackfaceCulling();
    }
    if (photographic && field().architecture() && !preview() && display.life && display.life_renderer) {
        LE_GPU_ZONE("Actors");
        display.life_renderer->draw(*display.life, view, lighting, coast != 0, maps);
    }
    // Coverage blends over the complete opaque scene, including the distant shore.
    if (field().architecture()) {
        LE_GPU_ZONE("Wires");
        const float h = static_cast<float>(std::max(1, GetRenderHeight()));
        const Vector3 viewport{static_cast<float>(std::max(1, GetRenderWidth())), h,
                               .5f * h / std::tan(view.fov * .5f * DEG2RAD)};
        SetShaderValue(wire_.shader, viewport_, &viewport, SHADER_UNIFORM_VEC3);
        SetShaderValue(wire_.shader, wire_eye_, &view.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(wire_.shader, wire_coast_, &coast, SHADER_UNIFORM_INT);
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        for (auto& part : wires_) DrawMesh(part.mesh, wire_, MatrixIdentity());
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    }
    if (photographic && display.weather && !preview()) {
        LE_ZONE("Precipitation");
        LE_GPU_ZONE("Precipitation");
        weather::draw_precipitation(view, field(), *display.weather, lighting);
    }
    if (display.features) draw_features(field());
    if (network_ && !comparing_) draw_paths(*network_, field(), view, display.road);
    EndMode3D();
    if (network_ && !comparing_) draw_nodes(*network_, graph(), camera, display.road);
}

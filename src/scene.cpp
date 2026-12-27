#include "scene.hpp"

#include <rlgl.h>
#include <raymath.h>

#include <algorithm>
#include <utility>
#include <filesystem>

namespace {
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

TerrainScene::TerrainScene() : material_(LoadMaterialDefault()) {
    material_.shader = load_shader("terrain.frag", "terrain.vert");
    if (!IsShaderValid(material_.shader) || material_.shader.id == rlGetShaderIdDefault()) return;
    eye_ = GetShaderLocation(material_.shader, "eye");
    mode_ = GetShaderLocation(material_.shader, "mode");
    contours_ = GetShaderLocation(material_.shader, "contours");
    range_ = GetShaderLocation(material_.shader, "elevations");
}

TerrainScene::~TerrainScene() {
    UnloadMaterial(material_);
}

TerrainScene::Part::~Part() {
    mesh.indices = nullptr;
    UnloadMesh(mesh);
}

bool TerrainScene::Part::upload(terrain::Section& data) {
    // raylib selects indexed drawing by testing mesh.indices even with a VAO.
    indices = std::move(data.indices);
    mesh.vertexCount = static_cast<int>(data.positions.size() / 3);
    mesh.triangleCount = static_cast<int>(indices.size() / 3);
    mesh.vertices = data.positions.data();
    mesh.normals = data.normals.data();
    mesh.indices = indices.data();
    UploadMesh(&mesh, false);
    mesh.vertices = nullptr;
    mesh.normals = nullptr;
    return mesh.vaoId && mesh.vboId && mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION] &&
           mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL] &&
           mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES];
}

bool TerrainScene::rebuild(terrain::Seed seed) {
    if (eye_ < 0 || mode_ < 0 || contours_ < 0 || range_ < 0) return false;
    const double start = GetTime();
    auto next = terrain::generate(seed);
    const double generated = GetTime();
    auto data = terrain::build_sections(next);
    std::vector<Part> parts(data.size());
    const double built = GetTime();
    int triangles = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].upload(data[i])) return false;
        triangles += parts[i].mesh.triangleCount;
    }
    timings_ = {(generated - start) * 1000, (built - generated) * 1000, (GetTime() - built) * 1000};
    // Commit only a complete replacement. Local parts release the previous VAOs.
    meshes_.swap(parts);
    field_ = std::move(next);
    seed_ = seed;
    triangles_ = triangles;
    return true;
}

namespace {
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

void TerrainScene::draw(const View& view, TerrainDisplay display) const {
    ClearBackground({210, 222, 228, 255});
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {150, 182, 205, 255},
                           {235, 235, 227, 255});
    const Camera3D camera{
        view.position, view.position + view.direction(), {0, 1, 0}, view.fov, CAMERA_PERSPECTIVE};
    const double near_plane = rlGetCullDistanceNear(), far_plane = rlGetCullDistanceFar();
    rlSetClipPlanes(0.08, 620);
    BeginMode3D(camera);
    rlSetClipPlanes(near_plane, far_plane);
    const int mode = static_cast<int>(display.mode), contours = display.contours;
    const Vector2 range{field().minimum(), field().maximum()};
    SetShaderValue(material_.shader, eye_, &view.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(material_.shader, mode_, &mode, SHADER_UNIFORM_INT);
    SetShaderValue(material_.shader, contours_, &contours, SHADER_UNIFORM_INT);
    SetShaderValue(material_.shader, range_, &range, SHADER_UNIFORM_VEC2);
    for (const auto& part : meshes_)
        DrawMesh(part.mesh, material_, MatrixIdentity());
    if (display.features) draw_features(field());
    EndMode3D();
}

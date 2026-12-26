#include "scene.hpp"

#include <rlgl.h>
#include <raymath.h>

#include <filesystem>

namespace {
Shader load_shader(const char* fragment_name) {
    const auto dir = std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders";
    const auto vertex = (dir / "reference.vert").string();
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

#include "scene.hpp"

#include <rlgl.h>

#include <filesystem>

ReferenceScene::ReferenceScene() {
    const auto dir = std::filesystem::path(GetApplicationDirectory()) / "assets" / "shaders";
    const auto vertex = (dir / "reference.vert").string();
    const auto fragment = (dir / "reference.frag").string();
    // LoadShader can silently substitute a built-in stage for a missing file.
    if (FileExists(vertex.c_str()) && FileExists(fragment.c_str())) {
        shader_ = LoadShader(vertex.c_str(), fragment.c_str());
    }
    if (!valid()) TraceLog(LOG_WARNING, "Cannot load reference shaders from %s", dir.string().c_str());
}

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

#include "r3d_frame.hpp"

#include <rlgl.h>
#include <external/glad.h>
#include <string_view>

namespace coastal {
Frame::Frame() {
    GLint count{};
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    bool arrays = false;
    for (int i = 0; i < count; ++i) {
        auto ext = glGetStringi(GL_EXTENSIONS, static_cast<unsigned>(i));
        if (ext && std::string_view(reinterpret_cast<const char*>(ext)) == "GL_ARB_texture_cube_map_array")
            arrays = true;
    }
    GLint units{};
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
    TraceLog(LOG_INFO, "R3D combined texture units %d", units);
    if (units < 62) return;
    if (!arrays) {
        TraceLog(LOG_WARNING, "R3D needs GL_ARB_texture_cube_map_array");
        return;
    }
    R3D_SetHint(R3D_HINT_DEFAULT_VIEWPORT_WIDTH, 1920);
    R3D_SetHint(R3D_HINT_DEFAULT_VIEWPORT_HEIGHT, 1080);
    R3D_SetHint(R3D_HINT_SHADOW_PAGE_SIZE, 2048);
    initialized_ = R3D_Init();
    if (!initialized_) return;
    light_ = R3D_LoadScreenBuffer(R3D_SCREEN_BUFFER_SCALE_FULL, R3D_SCREEN_BUFFER_FORMAT_RGBA16F,
                                  R3D_SCREEN_BUFFER_NEAREST);
    copy_ = R3D_LoadScreenShaderFromMemory("void fragment() { COLOR = FetchColor(PIXCOORD); }");
    restore_ = R3D_LoadScreenShaderFromMemory(R"(
        uniform sampler2D cameraLight;
        void fragment() { COLOR = FetchBuffer(cameraLight, PIXCOORD); }
    )");
    if (!valid()) return;
    R3D_SetScreenShaderOutput(copy_, light_);
    R3D_SetScreenShaderBuffer(restore_, "cameraLight", light_);
}

Frame::~Frame() {
    if (!initialized_) return;
    if (restore_) R3D_UnloadScreenShader(restore_);
    if (copy_) R3D_UnloadScreenShader(copy_);
    if (light_) R3D_UnloadScreenBuffer(light_);
    R3D_Close();
}

void Frame::begin(R3D_Camera camera, bool linear) {
    // FINAL writes directly to the bound camera FBO, bypassing the mapped RGB.
    R3D_SetScreenShaderChain(nullptr, R3D_SCREEN_SHADER_STAGE_SCENE, &copy_, linear ? 1 : 0);
    R3D_SetScreenShaderChain(nullptr, R3D_SCREEN_SHADER_STAGE_FINAL, &restore_, linear ? 1 : 0);
    RenderTexture target{};
    target.id = rlGetActiveFramebuffer();
    target.texture.width = GetRenderWidth();
    target.texture.height = GetRenderHeight();
    R3D_BeginPro(nullptr, camera, target, {});
}
}

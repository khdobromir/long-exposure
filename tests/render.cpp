#include "scene.hpp"

#include <cstdio>

namespace {
bool check_scene() {
    const ReferenceScene scene;
    if (!scene.valid()) return false;

    BeginDrawing();
    scene.draw({});
    // Read the back buffer after EndMode3D flushes the geometry, before swapping.
    Image frame = LoadImageFromScreen();
    EndDrawing();
    if (!IsImageValid(frame)) return false;
    const Color center = GetImageColor(frame, frame.width / 2, frame.height / 2);
    UnloadImage(frame);

    // The camera points at a coral cube. Its unshaded red channel is 255.
    std::printf("Center RGB: %d %d %d\n", center.r, center.g, center.b);
    return center.r > 130 && center.r < 250 && center.r > 1.5f * center.g && center.g > center.b;
}
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(320, 180, "Long Exposure render test");
    if (!IsWindowReady()) return 1;
    const bool success = check_scene();
    CloseWindow();
    return success ? 0 : 1;
}

#include "scene.hpp"

#include <cstdio>

namespace {
bool check_city() {
    const CityScene city(district::build());
    if (!city.valid()) return false;
    BeginDrawing();
    city.draw({});
    Image frame = LoadImageFromScreen();
    EndDrawing();
    if (!IsImageValid(frame)) return false;
    // Sample the same sight lines on scaled framebuffers.
    const auto road = GetImageColor(frame, frame.width / 2, frame.height * 8 / 9);
    const auto left = GetImageColor(frame, frame.width * 3 / 32, frame.height / 2);
    const auto right = GetImageColor(frame, frame.width * 29 / 32, frame.height / 2);
    UnloadImage(frame);
    std::printf("District: %d triangles, road/left/right red: %d %d %d\n", city.triangles(), road.r, left.r,
                right.r);
    // The sunlit left frontage is brighter than the right. Both are darker than the sky (204).
    return road.r > 20 && road.r < 150 && right.r > 50 && left.r < 190 && left.r > right.r + 15 &&
           !ColorIsEqual(left, road) && !ColorIsEqual(right, road);
}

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
    const bool success = check_scene() && check_city();
    CloseWindow();
    return success ? 0 : 1;
}

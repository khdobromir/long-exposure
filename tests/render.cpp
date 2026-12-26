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
    // A street framed by two different frontages, not an empty clear or a flat fallback.
    const auto road = GetImageColor(frame, 160, 160);
    const auto left = GetImageColor(frame, 30, 90);
    const auto right = GetImageColor(frame, 290, 90);
    UnloadImage(frame);
    std::printf("District: %d triangles, road/left/right red: %d %d %d\n", city.triangles(), road.r, left.r,
                right.r);
    return road.r > 20 && road.r < 150 && !ColorIsEqual(left, road) && !ColorIsEqual(right, road);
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

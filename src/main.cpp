#include "scene.hpp"

#include <cstdlib>

namespace {
class Window {
public:
    Window() {
        SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
        InitWindow(1280, 720, "Long Exposure");
    }
    ~Window() {
        if (IsWindowReady()) CloseWindow();
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
};

void draw_stats() {
    const char* vsync = IsWindowState(FLAG_VSYNC_HINT) ? "on" : "off";
    DrawRectangle(12, 12, 312, 36, {16, 20, 28, 220});
    DrawText(TextFormat("%d FPS   %.2f ms   VSync: %s", GetFPS(), GetFrameTime() * 1000, vsync),
             22, 20, 20, RAYWHITE);
}
} // namespace

int main() {
    const Window window;
    if (!IsWindowReady()) return EXIT_FAILURE;
    const ReferenceScene scene;
    if (!scene.valid()) return EXIT_FAILURE;

    SceneState state;
    bool show_stats = true;
    int frame_limit = 0;
    while (!WindowShouldClose()) {
        if (IsWindowMinimized()) {
            // Desktop raylib waits for events here unless FLAG_WINDOW_ALWAYS_RUN is set.
            PollInputEvents();
            continue;
        }

        const bool focused = IsWindowFocused();
        const int target = focused ? 60 : 10;
        if (target != frame_limit) {
            SetTargetFPS(target);
            frame_limit = target;
        }
        if (focused) {
            if (IsKeyPressed(KEY_F3)) show_stats = !show_stats;
            if (IsKeyPressed(KEY_F11)) ToggleFullscreen();
            if (IsKeyPressed(KEY_V)) {
                if (IsWindowState(FLAG_VSYNC_HINT)) ClearWindowState(FLAG_VSYNC_HINT);
                else SetWindowState(FLAG_VSYNC_HINT);
            }
        }
        state.update(GetFrameTime(), focused);

        BeginDrawing();
        scene.draw(state);
        if (show_stats) draw_stats();
        EndDrawing();
    }
}
